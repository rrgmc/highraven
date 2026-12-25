#include "watcher/UsageWatch.h"

#include "platform/core/AppPaths.h"
#include "platform/core/SessionVariables.h"
#include "protocol/Event.h"
#include "watcher/AccountIds.h"
#include "watcher/Agent.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/Log.h"
#include "watcher/TrackingPause.h"
#include "watcher/WatcherConfig.h"

#include <QJsonObject>
#include <QPointer>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// A sleep of the computer, or a clock that was set, is noticed after this at the latest.
constexpr std::chrono::milliseconds kLongestWait = 1min;
// What is known of an account that nobody uses is forgotten after this.
constexpr auto kForgetAfter = 24h;

} // namespace

UsageWatch::UsageWatch(const AppPaths &paths, const WatcherConfig &config, AccountIds &accounts,
                       const Options &options, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_config(config),
      m_accountIds(accounts),
      m_options(options)
{
    if (!m_options.clock) {
        m_options.clock = [] {
            return std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
        };
    }
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &UsageWatch::look);
}

UsageWatch::~UsageWatch() = default;

void UsageWatch::note(const Event &event)
{
    const Agent *agent = agentNamed(event.agent);
    if (event.accountId.isEmpty() || !agent || !agent->saysUsage())
        return;
    Account &account = m_accounts[{event.agent, event.accountId}];
    if (!event.accountPlace.isEmpty())
        account.place = event.accountPlace;
    account.used = std::max(account.used, std::min(event.time, now())); // it can come late
    if (event.type == EventType::TurnError && event.failure &&
        event.failure->reason == QLatin1StringView(kFailureLimit))
        account.isHurried = true;
    schedule();
}

void UsageWatch::followConfig()
{
    if (!m_config.usage.read) {
        ++m_turn;
        m_asking.reset();
        m_call.reset();
    }
    schedule();
}

void UsageWatch::stop()
{
    m_isStopped = true;
    ++m_turn;
    m_asking.reset();
    m_call.reset();
    m_timer.stop();
}

Time UsageWatch::dueAt(const Account &account, Time now) const
{
    // Also when the clock was set back.
    if (!isSet(account.asked) || account.asked > now)
        return now;
    const std::chrono::milliseconds interval = m_config.usage.interval;
    if (account.failures > 0) {
        const std::chrono::milliseconds pause =
            interval * (qint64(1) << std::min(account.failures, 10));
        return account.asked + std::max(interval, std::min(pause, m_options.longest));
    }
    Time due = account.asked + interval;
    if (account.isHurried)
        due = account.asked;
    if (account.good) {
        for (const UsageLimit &limit : account.good->limits) {
            if (limit.resetsAt > account.asked)
                due = std::min(due, limit.resetsAt + m_options.afterReset);
        }
    }
    return std::max(due, account.asked + m_options.least);
}

bool UsageWatch::mayAsk(const QString &agent) const
{
    return m_options.mayLookForPrograms ||
           (agent == claudeAgent().name() && !m_config.summaries.claude.isEmpty());
}

void UsageWatch::schedule()
{
    if (m_isStopped || m_asking)
        return;
    m_timer.stop();
    if (!m_config.usage.read)
        return;
    const Time now = this->now();
    std::optional<Time> first;
    for (const auto &[key, account] : m_accounts) {
        if (now - account.used <= m_options.inUse && mayAsk(key.agent))
            first = std::min(first.value_or(Time::max()), dueAt(account, now));
    }
    if (first)
        m_timer.start(std::clamp<std::chrono::milliseconds>(*first - now, 0ms, kLongestWait));
}

void UsageWatch::look()
{
    const Time now = this->now();
    std::erase_if(m_accounts,
                  [now](const auto &entry) { return now - entry.second.used > kForgetAfter; });
    if (isTrackingPaused(m_paths)) {
        m_timer.start(kLongestWait);
        return;
    }
    // The one that has waited longest.
    std::optional<Key> next;
    QString folder;
    Time due = now;
    const QList<AccountIds::Place> places = m_accountIds.places();
    for (auto &[key, account] : m_accounts) {
        const Time at = dueAt(account, now);
        if (now - account.used > m_options.inUse || !mayAsk(key.agent) || at > now)
            continue;
        const auto place = std::ranges::find_if(places, [&key](const AccountIds::Place &one) {
            return one.agent == key.agent && one.id == key.accountId;
        });
        if (place == places.end()) {
            // Such as the app's own account: no folder of ours is signed in to it. Later one can
            // be.
            account.asked = now;
            account.error = u"no config folder here is signed in to it"_s;
            continue;
        }
        const Time waitsSince = isSet(account.asked) ? at : kNoTime;
        if (!next || waitsSince < due) {
            next = key;
            folder = place->given;
            due = waitsSince;
        }
    }
    if (next)
        ask(*next, folder);
    else
        schedule();
}

void UsageWatch::ask(const Key &key, const QString &folder)
{
    m_asking = key;
    // Somebody else may have signed in since: their numbers are not those of the one before.
    m_accountIds.renew(key.agent, folder,
                       [self = QPointer(this), this, turn = ++m_turn,
                        folder](const AccountIds::Known &known) {
                           if (!self || turn != m_turn)
                               return;
                           if (known.id.isEmpty()) {
                               fail(u"it does not say which account it is"_s);
                               return;
                           }
                           if (known.id != m_asking->accountId) {
                               const Time used = m_accounts[*m_asking].used;
                               m_accounts.erase(*m_asking);
                               m_asking->accountId = known.id;
                               Account &account = m_accounts[*m_asking];
                               account.used = std::max(account.used, used);
                           }
                           m_accounts[*m_asking].place = known.place;
                           run(folder);
                       });
}

void UsageWatch::run(const QString &folder)
{
    const Agent *agent = agentNamed(m_asking->agent);
    const UsageCall call{
        folder, agent == &claudeAgent() ? m_config.summaries.claude : QString(),
        m_options.environment ? *m_options.environment : environmentWithoutSession()};
    QString error;
    auto command = agent->usageCommand(call, &error);
    if (!command) {
        finish(UsageAnswer::none(UsageReading::Trouble::NoAnswer, error));
        return;
    }
    command->folder = m_paths.dataFolder(App::Watcher); // no project's settings are there
    m_call = std::make_unique<ChildProcess>();
    connect(m_call.get(), &ChildProcess::finished, this, [this, agent](const ChildResult &result) {
        m_call.release()->deleteLater(); // this is its own signal
        if (result.end == ChildResult::End::Exited)
            finish(agent->usageIn(result.output, now()));
        else
            finish(UsageAnswer::none(UsageReading::Trouble::NoAnswer,
                                     result.end == ChildResult::End::TimedOut
                                         ? u"it took too long to answer"_s
                                         : u"it did not answer"_s));
    });
    m_call->start(*command);
}

void UsageWatch::finish(const UsageAnswer &answer)
{
    using enum UsageReading::Trouble;
    const Key key = *std::exchange(m_asking, std::nullopt);
    Account &account = m_accounts[key];
    const Time now = this->now();
    UsageReading reading;
    reading.agent = key.agent;
    reading.accountId = key.accountId;
    reading.accountPlace = account.place;
    reading.takenAt = now;
    reading.limits = answer.limits;
    reading.trouble = answer.trouble;
    if (answer.trouble != NoAnswer) {
        FormatCheck check;
        check.expect(Reading::Usage, answer.why.isEmpty(), answer.why);
        emit checked(key.agent, check);
    }
    const bool isGood = answer.trouble == None || answer.trouble == NoPlan;
    // A call that fails once says nothing against what was read a moment ago.
    const bool isToTell = isGood || !account.good || account.good->isOldAt(now);
    if (isGood) {
        account.asked = now;
        account.failures = 0;
        account.isHurried = false;
        account.error.clear();
        account.good = reading;
    } else {
        countFailure(account, answer.why);
    }
    if (isToTell)
        emit taken(reading);
    schedule();
}

void UsageWatch::fail(const QString &why)
{
    countFailure(m_accounts[*std::exchange(m_asking, std::nullopt)], why);
    schedule();
}

void UsageWatch::countFailure(Account &account, const QString &why)
{
    if (account.error != why)
        qCWarning(watcherLog).noquote()
            << "cannot read how much of the plan of" << account.place << "is used:" << why;
    account.asked = now();
    account.isHurried = false;
    ++account.failures;
    account.error = why;
}

QJsonArray UsageWatch::status() const
{
    QJsonArray json;
    for (const auto &[key, account] : m_accounts) {
        const Agent *agent = agentNamed(key.agent);
        json.append(
            QJsonObject{{"agent"_L1, agent->title()},
                        {"place"_L1, account.place},
                        {"read"_L1, account.good ? timeToText(account.good->takenAt) : QString()},
                        {"error"_L1, account.error}});
    }
    return json;
}

} // namespace highraven
