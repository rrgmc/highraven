#include "ui/data/ForgeDesk.h"

#include "protocol/Time.h"

#include <QTimer>

#include <algorithm>
#include <utility>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

using Outcome = ForgeAnswer::Outcome;
using Clock = std::chrono::steady_clock;

// As the collector does with a token that the forge refuses.
constexpr auto kRejectedPause = 1h;
// Without a word from the forge.
constexpr auto kLimitedPause = 5min;

Clock::duration pauseAfter(const ForgeAnswer &answer)
{
    if (answer.outcome == Outcome::Rejected)
        return kRejectedPause;
    if (answer.outcome != Outcome::RateLimited)
        return {};
    if (answer.retryAfter)
        return *answer.retryAfter;
    const auto now = std::chrono::system_clock::now();
    if (answer.quota && isSet(answer.quota->resetAt) && answer.quota->resetAt > now)
        return std::chrono::duration_cast<Clock::duration>(answer.quota->resetAt - now);
    return kLimitedPause;
}

} // namespace

ForgeDesk::ForgeDesk(CollectorClient &client, const ForgeLimits &limits, QObject *parent)
    : QObject(parent), m_client(client), m_calls(limits)
{
    connect(&client, &CollectorClient::reset, this, &ForgeDesk::load);
    connect(&client, &CollectorClient::settingsChanged, this, &ForgeDesk::load);
    connect(&client, &CollectorClient::stateChanged, this, [this] {
        // While it is only away, its tokens are still good.
        const CollectorClient::State state = m_client.state();
        if (state == CollectorClient::State::Refused ||
            state == CollectorClient::State::NoCollector ||
            state == CollectorClient::State::Connecting) {
            CollectorClient::cancel(std::exchange(m_reply, nullptr));
            take({});
        }
    });
    connect(&m_calls, &ForgeCalls::answered, this, &ForgeDesk::answered);
}

ForgeDesk::~ForgeDesk()
{
    CollectorClient::cancel(m_reply);
}

void ForgeDesk::load()
{
    CollectorClient::cancel(std::exchange(m_reply, nullptr)); // this is newer
    m_reply = m_client.get(u"/forges/access"_s, {}, this, [this](const auto &answer) {
        m_reply = nullptr;
        if (!answer.ok()) {
            // One that is too old for it, or that gives this computer none.
            if (answer.isNotFound() || answer.status == 403)
                take({});
            else
                qWarning("cannot load the access to GitHub and GitLab: %s",
                         qPrintable(answer.error));
            return;
        }
        QString error;
        const auto config = ForgeConfig::fromJson(answer.json.value("forges"_L1), error);
        if (!config)
            qWarning("the collector's access to GitHub and GitLab is not as expected: %s",
                     qPrintable(error));
        take(config.value_or(ForgeConfig()));
    });
}

void ForgeDesk::take(const ForgeConfig &config)
{
    if (config.entries() == m_config.entries())
        return;
    std::vector<Lane> lanes;
    for (const ForgeEntry &entry : config.entries()) {
        const auto same = std::ranges::find(m_lanes, entry, &Lane::entry);
        if (same != m_lanes.end()) {
            lanes.push_back(std::move(*same)); // it goes on as it was
            m_lanes.erase(same);
        } else {
            lanes.push_back({.key = ++m_lastKey, .entry = entry, .waiting = {}, .asked = {}});
        }
    }
    const std::vector<Lane> gone = std::exchange(m_lanes, std::move(lanes));
    m_config = config;
    for (const Lane &lane : gone)
        answerLater(lane.asked + lane.waiting,
                    {Outcome::Failed, {}, u"the token is not used any more"_s});
    emit changed();
}

void ForgeDesk::ask(const QString &repo, ForgeItem item, QObject *context, const Done &done)
{
    const auto entry = m_config.choose(repo);
    if (!entry) {
        answerLater({{item, context, done}},
                    {Outcome::Failed, {}, u"there is no token for %1"_s.arg(repo)});
        return;
    }
    Lane &lane = m_lanes.at(*entry);
    item.path = repo.section(u'/', 1);
    lane.waiting.append({item, context, done});
    askNext(lane);
}

void ForgeDesk::askNext(Lane &lane)
{
    if (!lane.asked.isEmpty() || lane.waiting.isEmpty())
        return;
    if (Clock::now() < lane.pausedUntil) {
        answerLater(std::exchange(lane.waiting, {}), {lane.whyPaused, {}, {}});
        return;
    }
    const qsizetype count = std::min<qsizetype>(lane.waiting.size(), maxItems(lane.entry.kind));
    lane.asked = lane.waiting.first(count);
    lane.waiting.remove(0, count);
    QList<ForgeItem> items;
    for (const Question &question : std::as_const(lane.asked))
        items.append(question.item);
    m_calls.ask(lane.key, lane.entry, items);
}

void ForgeDesk::answered(int key, const ForgeAnswer &answer)
{
    const auto lane = std::ranges::find(m_lanes, key, &Lane::key);
    if (lane == m_lanes.end())
        return; // its questions were answered when it went
    const QList<Question> asked = std::exchange(lane->asked, {});
    if (const auto pause = pauseAfter(answer); pause > Clock::duration::zero()) {
        lane->pausedUntil = Clock::now() + pause;
        lane->whyPaused = answer.outcome;
    }
    askNext(*lane);
    for (qsizetype i = 0; i < asked.size(); ++i) {
        answerLater({asked.at(i)}, {answer.outcome, answer.results.value(i), answer.error});
    }
}

// Never from within ask(), and with this in order whatever they do.
void ForgeDesk::answerLater(const QList<Question> &questions, const Answer &answer)
{
    for (const Question &question : questions) {
        if (question.context && question.done)
            QTimer::singleShot(0, question.context,
                               [done = question.done, answer] { done(answer); });
    }
}

} // namespace highraven
