#include "watcher/AnsweredApprovals.h"

#include "platform/core/SessionVariables.h"
#include "watcher/AccountIds.h"
#include "watcher/Agent.h"
#include "watcher/Log.h"
#include "watcher/SessionCache.h"
#include "watcher/SessionQueues.h"
#include "watcher/WatcherConfig.h"

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

constexpr int kMostFailures = 3;

// What says nothing of whether the session still waits.
bool isBesideTheWait(const Event &event)
{
    switch (event.type) {
    case EventType::Summary:
    case EventType::ProgressReport:
    case EventType::Details:
    case EventType::Seen:
    case EventType::PullRequestLink:
    case EventType::SubagentStart:
    case EventType::SubagentEnd:
        return true;
    default:
        return false;
    }
}

} // namespace

AnsweredApprovals::AnsweredApprovals(const AppPaths &paths, const WatcherConfig &config,
                                     SessionCache &cache, SessionQueues &queues,
                                     AccountIds &accounts, const Options &options, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_config(config),
      m_cache(cache),
      m_queues(queues),
      m_accounts(accounts),
      m_options(options)
{
    m_clock.start();
    m_timer.setSingleShot(true);
    m_timer.callOnTimeout(this, &AnsweredApprovals::lookAtAll);
    connect(&m_queues, &SessionQueues::sent, this, &AnsweredApprovals::follow);
    connect(&m_queues, &SessionQueues::turnMoved, this, &AnsweredApprovals::refresh);
    connect(&m_queues, &SessionQueues::stateTold, this, &AnsweredApprovals::hear);
}

AnsweredApprovals::~AnsweredApprovals() = default;

void AnsweredApprovals::follow(const Event &event)
{
    if (isBesideTheWait(event))
        return;
    const QString key = event.sessionKey();
    if (event.type == EventType::SessionEnd)
        m_toldToWait.remove(key);
    const Agent *agent = agentNamed(event.agent);
    const CachedSession *session = m_cache.find(key);
    // The end of a tool that asks a question comes with the answer.
    const bool asks = event.type == EventType::InputRequired && event.needs &&
                      event.needs->reason == "approval"_L1;
    if (!asks || !agent || !agent->listsSessions() || !session) {
        m_waits.remove(key);
        return; // a timer that finds nothing to do costs nothing
    }
    const QString &subagent = event.needs->subagentId;
    const bool mayLook = m_accounts.mayAsk(event.agent, session->configFolder);
    // A reminder is also a reason to look again after that was given up.
    if (const auto wait = m_waits.find(key); wait != m_waits.end() && (wait->mayLook || !mayLook)) {
        // A reminder of the same wait names no subagent.
        if (!subagent.isEmpty())
            wait->subagentId = subagent;
        wait->event = session->lastEventId;
        wait->worksSince.reset();
        wait->toldWorksSince.reset();
        return;
    }
    const qint64 now = m_clock.elapsed();
    const bool isTold = m_toldToWait.contains(key);
    m_waits.insert(key, {.place = {event.agent, session->configFolder},
                         .event = session->lastEventId,
                         .subagentId = subagent,
                         .since = now,
                         .next = now + (isTold ? m_options.most : m_options.first).count(),
                         .mayLook = mayLook,
                         .wasListed = isTold,
                         .worksSince = std::nullopt,
                         .toldWorksSince = std::nullopt,
                         .told = isTold ? now : -1});
    setTimer();
}

void AnsweredApprovals::hear(const QString &key, ListedSession state, const QDateTime &at)
{
    if (state == ListedSession::Waits)
        m_toldToWait.insert(key);
    else
        m_toldToWait.remove(key);
    const auto wait = m_waits.find(key);
    // Work that it tells of before it told of the wait is from before the wait.
    if (wait == m_waits.end() || (state == ListedSession::Works && !wait->wasListed))
        return;
    const bool works = state == ListedSession::Works;
    wait->told = m_clock.elapsed();
    wait->wasListed = wait->wasListed || state == ListedSession::Waits;
    wait->worksSince.reset();
    wait->toldWorksSince = works ? std::optional(at) : std::nullopt;
    wait->next = wait->told + (works ? m_options.settle : m_options.most).count();
    setTimer();
}

// An event that did not go out, or that says nothing of the wait.
void AnsweredApprovals::refresh(const QString &key)
{
    const auto wait = m_waits.find(key);
    if (wait == m_waits.end())
        return;
    if (const CachedSession *session = m_cache.find(key))
        wait->event = session->lastEventId;
    else
        m_waits.erase(wait);
}

void AnsweredApprovals::setTimer()
{
    std::optional<qint64> next;
    for (const Wait &wait : std::as_const(m_waits)) {
        const bool isDue = wait.toldWorksSince || (wait.mayLook && !m_calls.contains(wait.place));
        if (isDue && (!next || wait.next < *next))
            next = wait.next;
    }
    if (next)
        m_timer.start(std::chrono::milliseconds(std::max<qint64>(*next - m_clock.elapsed(), 0)));
    else
        m_timer.stop();
}

void AnsweredApprovals::lookAtAll()
{
    const qint64 now = m_clock.elapsed();
    const QStringList keys = m_waits.keys();
    for (const QString &key : keys) {
        const auto wait = m_waits.constFind(key);
        if (wait == m_waits.cend() || wait->next > now || !wait->toldWorksSince)
            continue;
        const Wait over = m_waits.take(key);
        m_queues.approvalGiven(key, over.event, over.subagentId, *over.toldWorksSince);
    }
    QList<Place> due;
    for (const Wait &wait : std::as_const(m_waits)) {
        if (wait.mayLook && wait.next <= now && !m_calls.contains(wait.place) &&
            !due.contains(wait.place))
            due.append(wait.place);
    }
    for (const Place &place : std::as_const(due)) {
        if (look(place))
            continue;
        for (Wait &wait : m_waits)
            wait.mayLook = wait.mayLook && wait.place != place;
    }
    setTimer();
}

bool AnsweredApprovals::look(const Place &place)
{
    QString error;
    const auto command =
        agentNamed(place.agent)
            ->sessionsCommand({.configFolder = place.configFolder,
                               .program = m_config.summaries.claude,
                               .environment = m_options.environment ? *m_options.environment
                                                                    : environmentWithoutSession()},
                              &error);
    if (!command) {
        qCWarning(watcherLog).noquote() << "cannot ask what the sessions do:" << error;
        return false;
    }
    ChildCommand asks = *command;
    asks.folder = m_paths.dataFolder(App::Watcher); // no project's settings are there
    asks.limit = m_options.limit;
    Call &call = m_calls[place];
    call.since = m_clock.elapsed();
    call.process = std::make_unique<ChildProcess>();
    connect(call.process.get(), &ChildProcess::finished, this,
            [this, place](const ChildResult &result) { looked(place, result); });
    call.process->start(asks);
    return true;
}

void AnsweredApprovals::looked(const Place &place, const ChildResult &result)
{
    const auto call = m_calls.find(place);
    const qint64 asked = call->second.since;
    call->second.process.release()->deleteLater(); // this is its own signal
    m_calls.erase(call);

    const auto listed =
        result.succeeded() ? agentNamed(place.agent)->sessionsIn(result.output) : std::nullopt;
    const qint64 now = m_clock.elapsed();
    const QStringList keys = m_waits.keys();
    for (const QString &key : keys) {
        Wait &wait = m_waits[key];
        // It says nothing of a newer one, nor more than the session said meanwhile.
        if (wait.place != place || !wait.mayLook || std::max(wait.since, wait.told) > asked ||
            wait.toldWorksSince)
            continue;
        const CachedSession *session = m_cache.find(key);
        if (!session) {
            m_waits.remove(key);
            continue;
        }
        if ((!listed && ++wait.failures >= kMostFailures) ||
            (!wait.wasListed && now - wait.since >= m_options.giveUp.count())) {
            wait.mayLook = false;
            continue;
        }
        const auto least = wait.told < 0 ? m_options.least : m_options.most;
        wait.next = now + std::clamp<qint64>((now - wait.since) / 10, least.count(),
                                             m_options.most.count());
        if (!listed)
            continue;
        wait.failures = 0;
        const ListedSession state = listed->value(session->id, ListedSession::Other);
        if (state != ListedSession::Works) {
            wait.wasListed = wait.wasListed || state == ListedSession::Waits;
            wait.worksSince.reset();
        } else if (wait.wasListed && !wait.worksSince) {
            wait.worksSince = QDateTime::currentDateTimeUtc();
            wait.next = now + m_options.settle.count();
        } else if (wait.wasListed) {
            const Wait over = m_waits.take(key);
            m_queues.approvalGiven(key, over.event, over.subagentId, *over.worksSince);
        }
    }
    setTimer();
}

} // namespace highraven
