#include "watcher/SessionQueues.h"

#include "watcher/AccountIds.h"
#include "watcher/Agent.h"
#include "watcher/EventSink.h"
#include "watcher/GitRepository.h"
#include "watcher/Log.h"
#include "watcher/OutsideFiles.h"
#include "watcher/ProgressText.h"
#include "watcher/PullRequests.h"
#include "watcher/PushedTags.h"
#include "watcher/Questions.h"
#include "watcher/SessionCache.h"
#include "watcher/Summaries.h"
#include "watcher/Text.h"
#include "watcher/ToolPaths.h"
#include "watcher/WatcherConfig.h"

#include <QCryptographicHash>
#include <QDir>
#include <QScopeGuard>
#include <QSet>
#include <QTimeZone>

#include <algorithm>

namespace highraven
{

using namespace std::chrono_literals;
using namespace Qt::StringLiterals;

namespace
{

// The repository that a tag was pushed from, whose remote "origin" has it.
QString pushFolder(const QString &folder)
{
    if (folder.isEmpty())
        return {};
    const QString repository = repositoryOf(folder);
    return repository.isEmpty() ? folder : repository;
}

constexpr qint64 kForgetQueueMs = std::chrono::milliseconds(24h).count();
// How long before a turn's own first event the agent can say that it works.
constexpr auto kTurnBegins = 2s;
// A tool's end that began after the turn's end, and still goes before it.
constexpr auto kOverlap = 2s;

Time toTime(const QDateTime &time)
{
    return Time(std::chrono::milliseconds(time.toMSecsSinceEpoch()));
}

QDateTime toDateTime(Time time)
{
    return QDateTime::fromMSecsSinceEpoch(time.time_since_epoch().count(), QTimeZone::UTC);
}

// What begins or ends something: a tool's end behind it belongs to what comes after.
bool isBoundary(const Event &event)
{
    switch (event.type) {
    case EventType::SessionStart:
    case EventType::TurnStart:
    case EventType::TurnEnd:
    case EventType::TurnError:
    case EventType::SessionEnd:
        return true;
    default:
        return false;
    }
}

// What a session says of itself on demand, beside its work.
bool isReport(const Event &event)
{
    return event.type == EventType::Summary || event.type == EventType::ProgressReport;
}

// What is no event of the session's own: it takes along none of what the collector is told once.
bool isBeside(const Event &event)
{
    return isReport(event) || event.type == EventType::PullRequestLink ||
           event.type == EventType::Details;
}

// The title of its agent, when the collector was not told of it. Says whether it has it.
bool addTitle(Event &event, const CachedSession *session)
{
    if (!session || !session->titleChanged || isBeside(event) ||
        event.type == EventType::SessionEnd)
        return false;
    event.title = session->title;
    event.titleSource = TitleSource::Custom;
    return true;
}

// A report of the session of an event, with nothing in it yet.
Event reportOf(const Event &end, QLatin1StringView what)
{
    Event event;
    event.agent = end.agent;
    event.nativeEvent = end.nativeEvent;
    event.machine = end.machine;
    event.accountId = end.accountId;
    event.accountPlace = end.accountPlace;
    event.sessionId = end.sessionId;
    event.time = end.time;
    event.cwd = end.cwd;
    event.project = end.project;
    event.id = end.id.section(u'-', 0, 0) + u'-' + what;
    return event;
}

// The report that the reply of a turn is, since our skill has the session reply with that and
// nothing else. Nothing when it holds none.
std::optional<Event> reportFrom(const Event &end, const CachedSession &session,
                                const QString &reply)
{
    if (session.reportAsked == Report::Progress) {
        Event event = reportOf(end, "progress"_L1);
        event.type = EventType::ProgressReport;
        event.progress = progressIn(reply);
        if (!event.progress)
            return std::nullopt;
        if (session.progressSchedule.isOfMod) // of which the skill knows nothing
            event.progress->everySeconds = session.progressSchedule.everySeconds;
        if (event.progress->everySeconds > 0)
            event.progress->until = session.progressSchedule.until;
        return event;
    }
    Event event = reportOf(end, "summary"_L1);
    event.type = EventType::Summary;
    event.summary = summaryToSend(reply);
    event.summarySource = SummarySource::Manual;
    event.everySeconds = session.summarySchedule.everySeconds;
    if (event.everySeconds > 0)
        event.until = session.summarySchedule.until;
    return event.summary.isEmpty() ? std::nullopt : std::optional(event);
}

} // namespace

// The event being handled in a session.
struct SessionQueues::Work {
    QString key;
    QString id; // the hand-over's
    AgentEvent read;
    QStringList repositories; // the folders of event.repos, in the same order
    Pushes pushes; // of event.tags and event.pushes, whose repositories are named with the others
    bool looksOn = false; // whether it goes out is up to the transcript
    // What I wrote since it was read last. Nothing when it cannot be read.
    std::optional<TranscriptRead> prompts = std::nullopt;
    QString title = {};     // that the agent shows, when it was looked for
    bool sawTokens = false; // a line of the transcript that is about them, readable or not
    std::optional<ProcessIdentity> gone = std::nullopt; // an end that the agent did not say
    QString brokenOffAfter = {};                        // the same for a turn, which was this
    std::optional<CachedSession::OpenTurn> openTurn = std::nullopt;
    QString approvedAfter = {}; // the event whose approval was given
    bool isArchived = false;    // an end that I made in the agent
};

// What the files say of the repositories that an event touches, and of those known before.
struct SessionQueues::Found {
    QString nearest; // the one that holds the session's folder
    QStringList touched;
    QStringList changed; // of those
    QStringList gone;    // known ones that were deleted
    QHash<QString, GitHead> heads;
    QSet<QString> worktrees;
};

SessionQueues::SessionQueues(const AppPaths &paths, const WatcherConfig &config,
                             SessionCache &cache, EventSink &sink, Summaries *summaries,
                             AccountIds *accounts, const Options &options, QObject *parent)
    : QObject(parent),
      m_config(config),
      m_cache(cache),
      m_sink(sink),
      m_summaries(summaries),
      m_accounts(accounts),
      m_options(options),
      m_projects(paths, options.askForRemote),
      m_throttle(config.heartbeat),
      m_handled([](const QString &) {})
{
    m_clock.start();
    connect(&m_prune, &QTimer::timeout, this, &SessionQueues::prune);
    m_prune.start(1h);
}

SessionQueues::~SessionQueues() = default;

void SessionQueues::followConfig()
{
    m_throttle.setInterval(m_config.heartbeat);
}

void SessionQueues::setHandled(std::function<void(const QString &)> handled)
{
    m_handled = std::move(handled);
}

void SessionQueues::take(const HandOver &handOver)
{
    auto read = readAgentEvent(handOver);
    if (const Agent *agent = agentNamed(handOver.agent)) {
        const Agent::HookFields fields = agent->hookFields();
        FormatCheck check;
        check.expect(Reading::Hooks,
                     !handOver.input.value(fields.event).toString().isEmpty() &&
                         !handOver.input.value(fields.session).toString().isEmpty(),
                     u"a hook has no %1 or no %2"_s.arg(fields.event, fields.session));
        m_formats.note(handOver.agent, check, QDateTime::currentDateTimeUtc());
    }
    if (!read) {
        m_handled(handOver.id); // it says nothing that anyone needs
        return;
    }
    if (read->sessionState) {
        emit stateTold(read->event.sessionKey(), *read->sessionState, handOver.at);
        m_handled(handOver.id);
        return;
    }
    // A hook names its transcript, and could name any file. It is where the agent keeps its own.
    for (QString *transcript : {&read->transcript, &read->subagentTranscript}) {
        if (isElsewhere(*transcript, {read->event.cwd, read->configFolder, QDir::homePath()}))
            transcript->clear();
    }
    const QString key = read->event.sessionKey();
    if (read->isApprovalState) {
        if (!isNews(key, *read)) {
            m_handled(handOver.id);
            return;
        }
    } else {
        follow(m_queues[key].approvals, *read);
    }
    // One that is lost costs a guess, and to write each to the spool while it waits costs more.
    if (read->event.type == EventType::ToolStart)
        m_handled(handOver.id);
    m_queues[key].waiting.append({handOver.id, std::move(*read), m_clock.elapsed()});
    advance(key);
}

// What an event of the session itself says of its approvals.
void SessionQueues::follow(Approvals &approvals, const AgentEvent &read)
{
    const Event &event = read.event;
    if (!event.subagentId.isEmpty())
        return;
    switch (event.type) {
    case EventType::ToolStart:
        approvals.tool = event.tool;
        approvals.step = read.callStep;
        approvals.asks = false;
        return; // of a call beside the one that waits, perhaps
    case EventType::InputRequired:
        approvals.asks = true;
        break;
    case EventType::TurnStart:
        approvals.turn = event.time;
        [[fallthrough]];
    case EventType::SessionStart:
    case EventType::ToolEnd:
    case EventType::TurnEnd:
    case EventType::TurnError:
        approvals.asks = false;
        break;
    default:
        return;
    }
    approvals.isOpen = false;
    approvals.moved = event.time;
}

// Whether this says something new of an approval. Then it becomes an event like the others.
bool SessionQueues::isNews(const QString &key, AgentEvent &read)
{
    Event &event = read.event;
    const CachedSession *session = m_cache.find(key);
    const auto queue = m_queues.find(key);
    // Without a hook of the session nothing is known of it, and this alone does not make one.
    if (queue == m_queues.end() && !session)
        return false;
    Approvals &approvals = queue == m_queues.end() ? m_queues[key].approvals : queue->approvals;
    if (event.time < approvals.heard)
        return false; // they overlap
    approvals.heard = event.time;
    const bool opens = event.type == EventType::InputRequired;
    if (approvals.asks || opens == approvals.isOpen || event.time < approvals.moved)
        return false;
    approvals.isOpen = opens;
    if (!opens && !(session && session->openTurn))
        return false; // the turn is over, so nothing works again
    if (opens)
        event.needs->tool = approvals.tool;
    // A declined approval can end the turn without a word: BrokenTurns still has to know the step.
    read.callStep = approvals.step;
    if (session) {
        event.cwd = session->folder;
        read.configFolder = session->configFolder;
    }
    return true;
}

// Whether the agent itself says when an approval is open in the turn that runs, so that silence
// means nothing. Another program can go on with a session, so it has to have said so in this turn.
bool SessionQueues::saysApprovals(const QString &key) const
{
    const auto queue = m_queues.constFind(key);
    return queue != m_queues.constEnd() && isSet(queue->approvals.heard) &&
           queue->approvals.heard + kTurnBegins >= queue->approvals.turn;
}

void SessionQueues::endSession(const QString &key, const ProcessIdentity &process,
                               const QDateTime &at, bool known)
{
    const CachedSession *session = m_cache.find(key);
    if (!session)
        return;
    AgentEvent read;
    Event &event = read.event;
    event.type = EventType::SessionEnd;
    event.agent = session->agent;
    event.sessionId = session->id;
    event.time = toTime(at);
    // Filled in when its turn comes. Until then it says whether the time of the end is known.
    event.lastSeenAt = known ? Time() : event.time;
    m_queues[key].waiting.append({{}, std::move(read), m_clock.elapsed(), process});
    advance(key);
}

void SessionQueues::endArchived(const QString &key, const QDateTime &at)
{
    const CachedSession *session = m_cache.find(key);
    if (!session || toTime(at) < session->newest)
        return;
    AgentEvent read;
    read.event.type = EventType::SessionEnd;
    read.event.agent = session->agent;
    read.event.sessionId = session->id;
    read.event.time = toTime(at);
    Waiting end{{}, std::move(read), m_clock.elapsed()};
    end.isArchived = true;
    m_queues[key].waiting.append(std::move(end));
    advance(key);
}

void SessionQueues::breakOffTurn(const QString &key, const QString &lastEventId,
                                 const QDateTime &at)
{
    const CachedSession *session = m_cache.find(key);
    if (!session)
        return;
    AgentEvent read;
    read.event.type = EventType::TurnEnd;
    read.event.agent = session->agent;
    read.event.sessionId = session->id;
    read.event.time = toTime(at);
    m_queues[key].waiting.append(
        {{}, std::move(read), m_clock.elapsed(), std::nullopt, lastEventId});
    advance(key);
}

void SessionQueues::approvalGiven(const QString &key, const QString &lastEventId,
                                  const QString &subagentId, const QDateTime &at)
{
    const CachedSession *session = m_cache.find(key);
    if (!session)
        return;
    AgentEvent read;
    read.event.type = EventType::ToolEnd;
    read.event.agent = session->agent;
    read.event.sessionId = session->id;
    read.event.subagentId = subagentId;
    read.event.time = toTime(at);
    m_queues[key].waiting.append(
        {{}, std::move(read), m_clock.elapsed(), std::nullopt, {}, lastEventId});
    advance(key);
}

bool SessionQueues::sendSeen(const QString &key, Time until, Time at)
{
    const CachedSession *session = m_cache.find(key);
    if (!session)
        return false;
    Event event;
    event.type = EventType::Seen;
    event.agent = session->agent;
    event.machine = m_config.machine;
    event.sessionId = session->id;
    event.time = at;
    event.seenUntil = until;
    const QString what = key + u'\n' + QString::number(until.time_since_epoch().count());
    event.id =
        QString::fromLatin1(
            QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha256).toHex().first(32)) +
        u"-seen"_s;
    return m_sink.send(event);
}

bool SessionQueues::isIdle() const
{
    return count() == 0 && m_milestoneReads == 0;
}

int SessionQueues::count() const
{
    qsizetype count = 0;
    for (const Queue &queue : m_queues)
        count += queue.waiting.size() + (queue.busy ? 1 : 0);
    return int(count);
}

// Begins the next event of a session, unless one is being handled or the next one is held.
void SessionQueues::advance(const QString &key)
{
    Queue &queue = m_queues[key];
    if (queue.busy)
        return;
    while (isSuperfluous(queue))
        queue.waiting.removeFirst();
    if (queue.waiting.isEmpty())
        return;
    if (qint64 remaining = 0; isHeld(queue, &remaining)) {
        if (!queue.hold) {
            queue.hold = std::make_shared<QTimer>();
            queue.hold->setSingleShot(true);
            queue.hold->setTimerType(Qt::PreciseTimer);
            connect(queue.hold.get(), &QTimer::timeout, this, [this, key] { advance(key); });
        }
        if (!queue.hold->isActive())
            queue.hold->start(std::chrono::milliseconds(remaining));
        return;
    }
    if (queue.hold)
        queue.hold->stop();
    if (queue.waiting.first().read.event.type == EventType::TurnEnd)
        takeToolsFirst(queue);

    Waiting next = queue.waiting.takeFirst();
    Event &event = next.read.event;
    // The collector goes by the time, so a tool's end that was handled first must not be newer: it
    // would set the session working again.
    if (event.type == EventType::TurnEnd && queue.lastTool > event.time &&
        queue.lastTool - event.time < kOverlap)
        event.time = queue.lastTool;
    if (event.type == EventType::ToolEnd && event.subagentId.isEmpty())
        queue.lastTool = std::max(queue.lastTool, event.time);
    queue.busy = true;
    queue.lastUsed = m_clock.elapsed();

    const auto work = std::make_shared<Work>();
    work->key = key;
    work->id = next.id;
    work->read = std::move(next.read);
    work->gone = next.gone;
    work->brokenOffAfter = next.brokenOffAfter;
    work->approvedAfter = next.approvedAfter;
    work->isArchived = next.isArchived;
    lookBeside(work);
}

// What only the agent's files say: what I wrote since it called its model last, and its title.
void SessionQueues::lookBeside(const WorkPointer &work)
{
    struct Beside {
        std::optional<TranscriptRead> prompts;
        QString title;
    };
    const AgentEvent &read = work->read;
    const Agent *agent = agentNamed(read.event.agent);
    const TranscriptFormat *format = agent && read.promptInTranscript && !read.transcript.isEmpty()
                                         ? agent->transcript().prompts
                                         : nullptr;
    if (!agent || (!format && !read.titleInNotes)) {
        findRepositories(work);
        return;
    }
    const CachedSession *session = m_cache.find(work->key);
    TranscriptPosition from;
    if (session)
        from.offset = std::max<qint64>(session->promptsReadTo, 0);
    m_aside.run(
        m_options.transcriptLimit,
        [path = read.transcript, from, format, agent, asks = read.titleInNotes,
         id = read.event.sessionId] {
            return Beside{format ? readTranscript(path, from, TranscriptKind::Session, *format)
                                 : std::nullopt,
                          asks ? agent->titleOf(id, path) : QString()};
        },
        [this, work](std::optional<Beside> found) {
            if (found) {
                work->prompts = std::move(found->prompts);
                work->title = found->title;
            }
            findRepositories(work);
        });
}

// Every tool has a start, and most are over in a moment: what the same one says next says it all.
bool SessionQueues::isSuperfluous(const Queue &queue)
{
    if (queue.waiting.isEmpty())
        return false;
    const Event &first = queue.waiting.first().read.event;
    return first.type == EventType::ToolStart &&
           std::any_of(queue.waiting.cbegin() + 1, queue.waiting.cend(),
                       [&first](const Waiting &waiting) {
                           return waiting.read.event.subagentId == first.subagentId &&
                                  waiting.read.event.type != EventType::Details &&
                                  !waiting.read.ownReports;
                       });
}

// The hooks of one session overlap, so a tool's end can arrive a moment after the turn's end that
// follows it, with the question that the turn ends in.
bool SessionQueues::isHeld(const Queue &queue, qint64 *remaining) const
{
    const Waiting &first = queue.waiting.first();
    if (first.read.event.type == EventType::ToolStart) {
        *remaining = first.arrived + m_options.startHold.count() - m_clock.elapsed();
        return *remaining > 0 && queue.waiting.size() == 1; // it holds up nobody else
    }
    if (first.read.event.type != EventType::TurnEnd)
        return false;
    *remaining = first.arrived + m_options.hold.count() - m_clock.elapsed();
    if (*remaining <= 0)
        return false;
    // Nothing that comes after one of these can go first any more.
    return std::none_of(queue.waiting.cbegin() + 1, queue.waiting.cend(),
                        [](const Waiting &waiting) { return isBoundary(waiting.read.event); });
}

void SessionQueues::takeToolsFirst(Queue &queue)
{
    const qint64 arrived = queue.waiting.first().arrived;
    qsizetype place = 0;
    for (qsizetype i = 1; i < queue.waiting.size(); ++i) {
        const Waiting &waiting = queue.waiting[i];
        const Event &event = waiting.read.event;
        const qint64 gap = waiting.arrived - arrived;
        if (isBoundary(event) || gap > m_options.hold.count())
            break;
        if (event.type != EventType::ToolEnd || !event.subagentId.isEmpty())
            continue;
        qCInfo(watcherLog).noquote().nospace()
            << event.sessionId.first(std::min<qsizetype>(event.sessionId.size(), 8))
            << ": a turn's end was held; the end of " << event.tool << " arrived " << gap
            << " ms after it and goes first";
        queue.waiting.move(i, place++);
    }
}

void SessionQueues::findRepositories(const WorkPointer &work)
{
    const Event &event = work->read.event;
    if (event.cwd.isEmpty() || event.type == EventType::SessionEnd) {
        record(work, std::nullopt);
        return;
    }
    QStringList known;
    if (const CachedSession *session = m_cache.find(work->key)) {
        for (const CachedSession::Repository &repository : session->repositories)
            known.append(repository.folder);
    }
    // Where a session starts is where it works, whatever it did before. One that goes on after a
    // compaction is wherever its shell was.
    const bool isStart = event.type == EventType::SessionStart && event.source != u"compact";
    const auto find = [call = work->read.call.value_or(ToolCall()), folder = event.cwd, known,
                       isStart] {
        Found found;
        found.nearest = repositoryOf(folder);
        found.touched = touchedRepositories(call, folder, isStart ? QStringList() : known);
        found.changed = changedRepositories(call, folder);
        for (const QString &repository : known) {
            if (!isRepository(repository))
                found.gone.append(repository);
        }
        for (const QString &repository : known + found.touched) {
            if (found.heads.contains(repository))
                continue;
            found.heads.insert(repository, readHead(repository));
            if (isWorktree(repository))
                found.worktrees.insert(repository);
        }
        return found;
    };
    m_aside.run(m_options.filesLimit, find, [this, work](const std::optional<Found> &found) {
        if (!found)
            qCWarning(watcherLog) << "the repositories of event" << work->id
                                  << "took too long to read";
        record(work, found);
    });
}

// Everything that needs no waiting: the cache, and what an event says from it.
void SessionQueues::record(const WorkPointer &work, const std::optional<Found> &found)
{
    AgentEvent &read = work->read;
    Event &event = read.event;
    event.machine = m_config.machine;
    if (work->gone || work->isArchived) {
        if (work->gone ? fillInEnd(event, *work->gone) : fillInArchive(event))
            finish(work);
        else
            end(work, true);
        return;
    }
    if (isLeftOfArchived(event)) {
        end(work, true);
        return;
    }
    if (!work->brokenOffAfter.isEmpty()) {
        if (!fillInBreak(read, work->brokenOffAfter)) {
            end(work, true);
            return;
        }
        work->openTurn = m_cache.find(work->key)->openTurn;
    }
    if (!work->approvedAfter.isEmpty() && !fillInApproval(read, work->approvedAfter)) {
        end(work, true);
        return;
    }
    const bool isCommand = !read.ownReports && (event.type == EventType::Summary ||
                                                event.type == EventType::PullRequestLink);
    const bool isDetails = event.type == EventType::Details || read.ownReports;
    if (isDetails && !m_cache.contains(work->key)) {
        end(work, true); // without a hook of the session nothing is known of it
        return;
    }
    if (read.ownReports) {
        m_cache.find(work->key)->noteOwnReports(*read.ownReports);
        m_cache.save(work->key);
        if (!event.progress && event.summary.isEmpty()) {
            end(work, true);
            return;
        }
    }
    addAccount(read, !isCommand && !isDetails && work->brokenOffAfter.isEmpty() &&
                         work->approvedAfter.isEmpty());

    if (event.type == EventType::SessionEnd) {
        if (isAlreadyEnded(read)) {
            end(work, true);
            return;
        }
        m_ends.insert(work->key, {event.time, std::nullopt, false});
        if (const CachedSession *ended = m_cache.find(work->key))
            addTerminal(event, *ended, false, ended->inTerminal);
        forget(work->key);
        askForNames(work);
        return;
    }
    if (read.failureInTranscript && !m_cache.find(work->key)) {
        end(work, true); // it came after the session's end, which says more
        return;
    }
    if (isDetails) {
        askForNames(work);
        return;
    }
    CachedSession *session = isCommand ? m_cache.find(work->key) : &m_cache.at(work->key);
    if (isCommand) {
        if (session) {
            if (event.type == EventType::Summary)
                session->summarizedByHand(toDateTime(event.time));
            else
                session->reportAsked = Report::None; // the skill was for this link
            m_cache.save(work->key);
        }
        askForNames(work);
        return;
    }

    const QString id = work->id.isEmpty() ? event.id : work->id;
    if (session->lastEventId != id) {
        if (work->prompts)
            session->takePrompts(read, *work->prompts);
        // What a hook says is newer than the file.
        const QString title = event.titleSource == TitleSource::Custom ? event.title : work->title;
        if (!title.isEmpty() && title != session->title) {
            session->title = title;
            session->titleChanged = true;
        }
        const bool goesOn = event.type == EventType::TurnStart && session->goesOn(read);
        if (goesOn || (event.type == EventType::TurnStart && session->isInOtherTurn(read))) {
            // The work that it waited for is over, or the skill was typed into other work.
            event.type = EventType::ToolEnd;
            event.title.clear();
            event.titleSource = TitleSource::None;
            read.prompt.clear();
            // Nor is it a second report when that prompt was one of our skills.
            event.forReport = false;
            read.isForReport = false;
            read.report = Report::None;
            if (goesOn)
                session->reportTurn = false;
        }
        session->agent = event.agent;
        session->id = event.sessionId;
        session->accountId = event.accountId;
        session->accountPlace = event.accountPlace;
        session->configFolder = read.configFolder;
        if (!event.cwd.isEmpty())
            session->folder = event.cwd;
        // By this machine's clock, not the event's time, which a queue can make old.
        session->lastEvent = QDateTime::currentDateTimeUtc();
        session->lastEventId = id;
        event.resumes = session->resumedBy(read);
        session->record(read, m_config.summaries.prompts);
        noteFormats(*session, read.check);
        if (event.open)
            session->localLink = event.open->local;
        const bool wasInTerminal = session->inTerminal;
        noteProcess(*session, read);
        addTerminal(event, *session, session->inTerminal, wasInTerminal);
    }
    if (found) {
        session->forget(found->gone);
        session->touch(found->touched, toDateTime(event.time), found->changed);
        event.repos.emplace();
        for (const CachedSession::Repository &repository : std::as_const(session->repositories)) {
            const GitHead head = found->heads.value(repository.folder);
            event.repos->append(
                {.dir = relativeRepository(repository.folder, event.cwd, found->nearest),
                 .repo = {}, // asked for once it is known that the event goes out
                 .branch = head.branch,
                 .headSha = head.commit,
                 .touchedAt = toTime(repository.touched),
                 .changedAt = repository.changed.isValid() ? toTime(repository.changed) : kNoTime,
                 .isWorktree = found->worktrees.contains(repository.folder)});
            work->repositories.append(repository.folder);
        }
    }
    if (read.call) {
        event.prUrls = pullRequestsOf(*read.call);
        work->pushes = pushesOf(*read.call, event.cwd);
        // Without a repository for now, which addNames() gives: so that it goes out.
        for (const TagPush &push : std::as_const(work->pushes.tags))
            event.tags.append({push.repo, push.name});
        for (const PushedBranch &push : std::as_const(work->pushes.branches))
            event.pushes.append({push.repo, push.name, push.sha});
    }
    if (session->tasksChanged)
        event.tasks = session->tasks.tasks();
    if (event.type == EventType::TurnEnd) {
        addTurnEnd(event, *session, read.ciWatches);
        addReplyQuestion(event, *session, read.reply);
        // Whatever the turn ends with. The collector does not keep a session at work for good on
        // it: a server that was left running never ends (docs/protocol.md, "Background").
        if (read.leavesWork)
            event.background = true;
    }
    if (read.remoteInTranscript)
        addRemoteLinks(event, session->tokens.remoteSession());
    // Only the transcript says whether the session has gone on after an approval of its own.
    work->looksOn =
        event.type == EventType::ToolEnd && event.subagentId.isEmpty() &&
        !read.transcript.isEmpty() &&
        std::any_of(session->approvals.begin(), session->approvals.end(),
                    [](const CachedSession::Approval &one) { return one.subagentId.isEmpty(); });
    // A tool's start is only there to guess from the silence after it.
    const bool isNoGuess = event.type == EventType::ToolStart && event.subagentId.isEmpty() &&
                           saysApprovals(work->key);
    const bool isOut = !isNoGuess && (work->looksOn || goesOut(read, *session, true));
    m_cache.save(work->key);
    if (event.type == EventType::ToolEnd)
        lookForMilestone(*work);

    if (!isOut) {
        end(work, true);
        return;
    }
    askForNames(work);
}

// What the session wrote of itself since it was looked at last, while it goes on. The event need
// not wait for it.
void SessionQueues::lookForMilestone(const Work &work)
{
    const AgentEvent &read = work.read;
    const CachedSession *session = m_cache.find(work.key);
    const Agent *agent = agentNamed(read.event.agent);
    const TranscriptFormat *format = agent ? agent->transcript().milestones : nullptr;
    if (!session || !format || session->milestonesReadTo < 0 || read.transcript.isEmpty() ||
        !read.event.subagentId.isEmpty())
        return;
    TranscriptPosition from;
    from.offset = session->milestonesReadTo;
    Event report = reportOf(read.event, "milestone"_L1);
    report.type = EventType::ProgressReport;
    ++m_milestoneReads;
    m_aside.run(
        m_options.transcriptLimit,
        [path = read.transcript, from, format] {
            return readTranscript(path, from, TranscriptKind::Session, *format);
        },
        [this, key = work.key, from = from.offset,
         report](std::optional<std::optional<TranscriptRead>> found) mutable {
            --m_milestoneReads;
            const auto tellIdle = qScopeGuard([this] {
                if (isIdle())
                    emit becameIdle();
            });
            CachedSession *known = m_cache.find(key);
            // Another one that looked at the same time was first, or the schedule is over.
            if (!found || !*found || !known || known->milestonesReadTo != from)
                return;
            const TranscriptRead &its = **found;
            known->milestonesReadTo = its.position.offset;
            if (its.milestone && !its.restarted) { // else they can be old ones
                report.progress = its.milestone;
                report.progress->everySeconds = known->progressSchedule.everySeconds;
                report.progress->until = known->progressSchedule.until;
                m_sink.send(report);
                known->progressedByHand(*report.progress, QDateTime::currentDateTimeUtc());
            }
            m_cache.save(key);
        });
}

// Only a hook knows its config folder. For anything else, and while the account is not known, what
// was said of the session before counts.
void SessionQueues::addAccount(AgentEvent &read, bool isOfHook) const
{
    Event &event = read.event;
    const CachedSession *session = m_cache.find(event.sessionKey());
    const bool isKnown = session && !session->accountId.isEmpty();
    if (m_accounts && isOfHook && !(read.isAccountUnsure && isKnown)) {
        const AccountIds::Known account = m_accounts->of(read);
        event.accountId = account.id;
        event.accountPlace = account.place;
        read.check.add(account.check);
    }
    if (event.accountId.isEmpty() && isKnown) {
        event.accountId = session->accountId;
        event.accountPlace = session->accountPlace;
    }
}

// Whether this end, which the agent's own hook says, comes after endSession() has said it.
bool SessionQueues::isAlreadyEnded(const AgentEvent &read) const
{
    const QString key = read.event.sessionKey();
    const auto last = m_ends.constFind(key);
    return last != m_ends.constEnd() && last->gone && !m_cache.contains(key) &&
           (read.process.kind == SessionProcess::Kind::NotSaid ||
            read.process.process == *last->gone);
}

// Whether this comes from work that a session left when I archived it, such as the end of a
// command. It would make a session that works out of one that is over.
bool SessionQueues::isLeftOfArchived(const Event &event) const
{
    if (event.type == EventType::SessionStart || event.type == EventType::TurnStart ||
        isReport(event) || event.type == EventType::PullRequestLink)
        return false;
    const auto last = m_ends.constFind(event.sessionKey());
    return last != m_ends.constEnd() && last->isArchived && !m_cache.contains(event.sessionKey());
}

// The newest event says what runs the session, not the last one that came: hooks overlap, and what
// was spooled comes late.
void SessionQueues::noteProcess(CachedSession &session, const AgentEvent &read)
{
    const Event &event = read.event;
    // What comes after the end of its session says nothing of one that is open.
    const auto last = m_ends.constFind(event.sessionKey());
    const bool isLate = last != m_ends.constEnd() && event.time <= last->time;
    if (isLate || event.time < session.newest)
        return;
    session.newest = event.time;
    if (read.process.kind == SessionProcess::Kind::NotSaid)
        return;
    session.inTerminal = read.process.inTerminal;
    std::optional<ProcessIdentity> process;
    if (read.process.kind == SessionProcess::Kind::Known)
        process = read.process.process;
    if (session.process == process)
        return;
    session.process = process;
    emit processesChanged();
}

// Whether its own computer can show the terminal of the session. An agent without links never says
// where to open its sessions, so it is said for those too, also when it is over. For one with links
// an event that says nothing leaves them as they are.
void SessionQueues::addTerminal(Event &event, const CachedSession &session, bool isInTerminal,
                                bool wasInTerminal)
{
    if (!event.open && !session.localLink && (isInTerminal || wasInTerminal))
        event.open.emplace();
    if (event.open)
        event.open->terminal = isInTerminal;
}

// The end of a session whose process is gone. False when that is not its end, or not any more.
bool SessionQueues::fillInEnd(Event &event, const ProcessIdentity &gone) const
{
    const CachedSession *session = m_cache.find(event.sessionKey());
    if (!session || session->process != gone)
        return false;
    // The same for the same end, so that one that is sent twice counts once. Another when the
    // process was heard of again, as from a hook that outlived it.
    const QString what = event.sessionKey() + u'\n' + QString::number(gone.id) + u'\n' +
                         gone.started + u'\n' + session->lastEventId;
    event.id =
        QString::fromLatin1(
            QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha256).toHex().first(32)) +
        u"-gone"_s;
    event.origin = EventOrigin::Liveness;
    event.reason = u"process_exit"_s;
    fillInPlaces(event, *session);
    // A hook notes its time once it runs, which can be just after the end of what started it.
    event.time = std::max(event.time, session->newest);
    if (isSet(event.lastSeenAt))
        event.lastSeenAt = session->newest;
    return true;
}

// The end of a session that I archived. False when it has gone on since, or has ended meanwhile.
bool SessionQueues::fillInArchive(Event &event) const
{
    const CachedSession *session = m_cache.find(event.sessionKey());
    if (!session || event.time < session->newest)
        return false;
    // The same for the same archiving, so that one that is sent twice counts once.
    const QString what =
        event.sessionKey() + u'\n' + QString::number(event.time.time_since_epoch().count());
    event.id =
        QString::fromLatin1(
            QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha256).toHex().first(32)) +
        u"-archived"_s;
    event.origin = EventOrigin::Protocol;
    event.confidence = Confidence::Announced;
    event.reason = u"archived"_s;
    fillInPlaces(event, *session);
    return true;
}

// What an end that the agent did not say has from the session: whose it is, and where it opens.
void SessionQueues::fillInPlaces(Event &event, const CachedSession &session)
{
    event.accountId = session.accountId;
    event.accountPlace = session.accountPlace;
    if (session.localLink)
        event.open = OpenLinks{.web = {}, .app = {}, .local = *session.localLink};
    addTerminal(event, session, false, session.inTerminal);
}

// The session has ended.
void SessionQueues::forget(const QString &key)
{
    m_cache.remove(key);
    if (m_summaries)
        m_summaries->forget(key);
    m_throttle.forget(key);
    emit processesChanged();
}

void SessionQueues::addTurnEnd(Event &event, const CachedSession &session,
                               const QList<CiWait> &watches) const
{
    // An offer to archive the session is no question: nothing is left to do there. A tool made it,
    // or the turn's end itself, as the agent has it. Any other question wins over it.
    const bool isOffer =
        session.offersArchive && !session.question.isEmpty() && !session.questionOpen;
    if (!isOffer && (!session.question.isEmpty() || session.questionOpen))
        event.needs = Needs{.reason = u"question"_s,
                            .message = session.question,
                            .tool = {},
                            .subagentId = {},
                            .canWait = session.questionCanWait && !session.questionOpen,
                            .options = session.options,
                            .questions = session.questions};
    event.offersArchive = (event.offersArchive || isOffer) && !event.needs;
    // A watch is one only while it runs, so it ends with the turn that it was left by.
    event.waitPr = waitedFor(session.waits + watches);
}

// What the turn's reply asks, when the agent has not said itself that it asks something.
void SessionQueues::addReplyQuestion(Event &event, const CachedSession &session,
                                     const QString &reply) const
{
    // The reply ends with the words of the offer too.
    if (event.type != EventType::TurnEnd || event.needs || event.offersArchive ||
        session.isOfReport(event))
        return;
    const QString question = replyQuestion(withoutMilestones(reply));
    if (question.isEmpty())
        return;
    // Nothing says that the agent stops for it.
    event.needs = Needs{.reason = u"question"_s,
                        .message = question,
                        .tool = {},
                        .subagentId = {},
                        .canWait = true};
    event.origin = EventOrigin::Text;
    event.confidence = Confidence::Inferred;
}

// The end of a turn that was broken off without a word. False when the session has gone on.
bool SessionQueues::fillInBreak(AgentEvent &read, const QString &after) const
{
    Event &event = read.event;
    const CachedSession *session = m_cache.find(event.sessionKey());
    if (!session || !session->openTurn || session->lastEventId != after)
        return false;
    // The same for the same turn, so that one that is sent twice counts once.
    const QString what = event.sessionKey() + u'\n' + after;
    event.id =
        QString::fromLatin1(
            QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha256).toHex().first(32)) +
        u"-broken"_s;
    event.origin = EventOrigin::Text;
    event.confidence = Confidence::Announced;
    event.stopReason = kStopCanceled;
    event.accountId = session->accountId;
    event.accountPlace = session->accountPlace;
    event.cwd = session->folder;
    event.time = std::max(event.time, session->newest);
    read.configFolder = session->configFolder;
    read.transcript = session->openTurn->transcript;
    read.model = session->model;
    return true;
}

// The same for the sign that the session works again. No tool has ended, but the protocol has no
// other word for it.
bool SessionQueues::fillInApproval(AgentEvent &read, const QString &after) const
{
    Event &event = read.event;
    const CachedSession *session = m_cache.find(event.sessionKey());
    if (!session || session->lastEventId != after)
        return false;
    const QString what = event.sessionKey() + u'\n' + after;
    event.id =
        QString::fromLatin1(
            QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha256).toHex().first(32)) +
        u"-approved"_s;
    event.origin = EventOrigin::Protocol;
    event.confidence = Confidence::Announced;
    event.accountId = session->accountId;
    event.accountPlace = session->accountPlace;
    event.cwd = session->folder;
    event.time = std::max(event.time, session->newest);
    read.configFolder = session->configFolder;
    if (session->openTurn)
        read.transcript = session->openTurn->transcript;
    read.model = session->model;
    return true;
}

// Whether a tool's end, which says that the session works, does so beside something that still
// waits for me: a question that the agent did not stop for, or an approval of another call.
// `hasGoneOn`: the model has replied since the session's own approvals, so they are over, declined
// ones too.
bool SessionQueues::saysNothingOfAWait(const AgentEvent &read, CachedSession &session,
                                       bool hasGoneOn)
{
    const Event &event = read.event;
    if (event.type != EventType::ToolEnd || read.question) // the answer itself
        return false;
    // What a subagent has replied since is not looked at, so any end of its tools counts.
    if (hasGoneOn || !event.subagentId.isEmpty()) {
        session.approvals.removeIf([&event](const CachedSession::Approval &one) {
            return one.subagentId == event.subagentId;
        });
    }
    // The collector itself keeps a question when a subagent works.
    return !session.approvals.isEmpty() || (session.questionOpen && event.subagentId.isEmpty());
}

bool SessionQueues::goesOut(AgentEvent &read, CachedSession &session, bool hasGoneOn)
{
    // The end of what went on after the turn: what the session then does comes with its next turn.
    const bool isLeftWork = read.event.type == EventType::ToolEnd &&
                            read.event.subagentId.isEmpty() && session.turnOver;
    if (isLeftWork || saysNothingOfAWait(read, session, hasGoneOn)) {
        if (read.event.prUrls.isEmpty() && read.event.tags.isEmpty() && read.event.pushes.isEmpty())
            return false;
        read.event.type = EventType::PullRequestLink; // which says nothing else
        read.event.tasks.reset();
    }
    addTitle(read.event, &session); // which passes the throttle
    return m_throttle.passes(read.event);
}

// Asks git for the projects that are not known yet, all at once.
void SessionQueues::askForNames(const WorkPointer &work)
{
    QStringList folders = work->repositories;
    if (const QString &cwd = work->read.event.cwd; !cwd.isEmpty() && !folders.contains(cwd))
        folders.append(cwd);
    const auto addFolder = [&folders](const QString &of) {
        if (const QString folder = pushFolder(of); !folder.isEmpty() && !folders.contains(folder))
            folders.append(folder);
    };
    for (const TagPush &push : std::as_const(work->pushes.tags))
        addFolder(push.folder);
    for (const PushedBranch &push : std::as_const(work->pushes.branches))
        addFolder(push.folder);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    folders.removeIf(
        [&](const QString &folder) { return m_projects.known(folder, now).has_value(); });
    if (folders.isEmpty()) {
        addNames(work);
        return;
    }
    const auto left = std::make_shared<qsizetype>(folders.size());
    for (const QString &folder : std::as_const(folders)) {
        m_aside.run(
            m_options.gitLimit, [ask = m_options.askForRemote, folder] { return ask(folder); },
            [this, work, left, folder](const std::optional<std::optional<QString>> &remote) {
                m_projects.remember(folder, remote.value_or(std::nullopt),
                                    QDateTime::currentDateTimeUtc());
                if (--*left == 0)
                    addNames(work);
            });
    }
}

void SessionQueues::addNames(const WorkPointer &work)
{
    Event &event = work->read.event;
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!event.cwd.isEmpty())
        event.project = m_projects.known(event.cwd, now).value_or(Project()).name;
    for (qsizetype i = 0; i < work->repositories.size(); ++i)
        (*event.repos)[i].repo =
            m_projects.known(work->repositories[i], now).value_or(Project()).repository;
    event.tags.clear();
    const auto repoOf = [this, now](const auto &push) {
        return push.repo.isEmpty()
                   ? m_projects.known(pushFolder(push.folder), now).value_or(Project()).repository
                   : push.repo;
    };
    for (const TagPush &push : std::as_const(work->pushes.tags)) {
        const QString repo = repoOf(push);
        const TagLink tag{repo, push.name};
        if (isRepoName(repo) && isTagName(push.name) && !event.tags.contains(tag))
            event.tags.append(tag);
    }
    event.pushes.clear();
    for (const PushedBranch &push : std::as_const(work->pushes.branches)) {
        const BranchPush branch{repoOf(push), push.name, push.sha};
        if (isRepoName(branch.repo) && isTagName(branch.branch) && !event.pushes.contains(branch))
            event.pushes.append(branch);
    }
    readTokens(work);
}

void SessionQueues::readTokens(const WorkPointer &work)
{
    const AgentEvent &read = work->read;
    // At a question, for where it can be answered, and whether it has to be.
    const bool asks = read.event.type == EventType::InputRequired &&
                      (read.remoteInTranscript || read.reviewInTranscript);
    const bool ofSession =
        (read.event.type == EventType::TurnEnd || asks || read.failureInTranscript ||
         read.failureReasonInTranscript || work->looksOn) &&
        !read.transcript.isEmpty();
    const bool ofSubagent = read.event.type == EventType::SubagentEnd &&
                            !read.subagentTranscript.isEmpty() && !read.event.subagentId.isEmpty();
    if (!ofSession && !ofSubagent) {
        finish(work);
        return;
    }
    QElapsedTimer since;
    since.start();
    readTokensAgain(work, since, false);
}

// The last reply of a turn, or its error, may not be in the file yet, or not whole.
void SessionQueues::readTokensAgain(const WorkPointer &work, const QElapsedTimer &since,
                                    bool anyReply)
{
    struct Reading {
        SessionTokens tokens;
        std::optional<TranscriptRead> read;
    };
    const CachedSession *session = m_cache.find(work->key);
    const Agent *agent = agentNamed(work->read.event.agent);
    if (!session || !agent) {
        finish(work);
        return;
    }
    const bool ofSession = work->read.event.type != EventType::SubagentEnd;
    const auto look = [tokens = session->tokens, &format = agent->transcript(), ofSession,
                       id = work->read.event.subagentId,
                       path = ofSession ? work->read.transcript
                                        : work->read.subagentTranscript]() mutable {
        Reading reading;
        reading.read =
            ofSession ? tokens.readSession(path, format) : tokens.readSubagent(id, path, format);
        reading.tokens = std::move(tokens);
        return reading;
    };
    m_aside.run(
        m_options.transcriptLimit, look,
        [this, work, since, anyReply, ofSession](std::optional<Reading> reading) {
            const AgentEvent &event = work->read;
            const bool ofTurn = event.event.type == EventType::TurnEnd;
            CachedSession *session = m_cache.find(work->key);
            if (!reading || !reading->read || !session) { // no such file, or too slow
                if (session && work->looksOn && !goesOut(work->read, *session, true))
                    end(work, true);
                else
                    finish(work);
                return;
            }
            session->tokens = std::move(reading->tokens);
            noteFormats(*session, reading->read->check);
            work->sawTokens =
                work->sawTokens || reading->read->check.has(highraven::Reading::Tokens);
            if (event.replyInTranscript && !reading->read->reply.isEmpty())
                work->read.reply = reading->read->reply;
            const bool found = event.replyInTranscript ? !event.reply.isEmpty()
                                                       : anyReply || reading->read->anyReply;
            const bool whole = found && !reading->read->pending;
            const bool failed =
                !event.event.turnId.isEmpty() && session->tokens.failedTurn() == event.event.turnId;
            // A turn that was broken off may have had no reply.
            if (reading->read->failure &&
                (event.failureReasonInTranscript || (event.failureInTranscript && failed)))
                work->read.event.failure = reading->read->failure;
            const bool waits = event.failureInTranscript ? !failed
                               : event.failureReasonInTranscript
                                   ? !reading->read->failure
                                   : ofTurn && !whole && event.event.stopReason != kStopCanceled;
            if (waits && !since.hasExpired(m_options.transcriptWait.count())) {
                QTimer::singleShot(
                    m_options.transcriptPause, Qt::PreciseTimer, this,
                    [this, work, since, found] { readTokensAgain(work, since, found); });
                return;
            }
            // A turn that ended has a reply. With none in all of the file, not even one that cannot
            // be read, the lines themselves are others now.
            if (waits && ofTurn && !event.failureInTranscript && !work->sawTokens &&
                reading->read->position.offset > 0 && session->tokens.total() == TokenUse()) {
                FormatCheck check;
                check.wrong(highraven::Reading::Tokens, u"the transcript has no replies"_s);
                noteFormats(*session, check);
            }
            // Another try goes on with the turn, or an earlier one has reported it.
            const bool noFailure =
                event.failureInTranscript && (!failed || session->failedTurn == event.event.turnId);
            if (event.failureInTranscript && failed)
                session->failedTurn = event.event.turnId;
            const bool isReviewed = event.reviewInTranscript && session->tokens.isReviewed();
            if (isReviewed)
                session->approvals.removeOne({event.event.subagentId, event.callId});
            const bool isOut = !noFailure && !isReviewed &&
                               (!work->looksOn || goesOut(work->read, *session, found));
            if (event.replyInTranscript) {
                session->noteReply(event.event, event.reply);
                addReplyQuestion(work->read.event, *session, event.reply);
            }
            m_cache.save(work->key);
            if (!isOut) {
                end(work, true);
                return;
            }
            if (work->read.remoteInTranscript && ofSession)
                addRemoteLinks(work->read.event, session->tokens.remoteSession());
            if (ofSession && !ofTurn) { // a question, and the turn is still to be counted
                finish(work);
                return;
            }
            const TokenUse total = session->tokens.total();
            work->read.event.tokens =
                Tokens{.model = session->model.isEmpty() ? session->tokens.model() : session->model,
                       .effort = session->effort,
                       .context = session->tokens.context(),
                       .window = session->window > 0 ? session->window : session->tokens.window(),
                       .input = total.input,
                       .cacheWrite = total.cacheWrite,
                       .cacheRead = total.cacheRead,
                       .output = total.output};
            finish(work);
        });
}

// Once for each session, and again when they are others, as after an update of the agent. Not with
// what is no event of its own: the collector learns nothing else from those.
void SessionQueues::addCapabilities(Event &event, CachedSession *session)
{
    const Agent *agent = agentNamed(event.agent);
    const auto now = agent ? agent->capabilities() : std::nullopt;
    if (!now || isBeside(event) || (session && session->capabilities == now))
        return;
    event.capabilities = now;
    if (!session)
        return;
    session->capabilities = now;
    m_cache.save(event.sessionKey());
}

void SessionQueues::noteFormats(CachedSession &session, const FormatCheck &check)
{
    session.note(check);
    m_formats.note(session.agent, check, QDateTime::currentDateTimeUtc());
}

// With what the collector was not told yet. That is said only once, so it is kept until the event
// is safe, and what is no event of the session's own does not take it.
void SessionQueues::noteFormats(const QString &agent, const FormatCheck &check)
{
    m_formats.note(agent, check, QDateTime::currentDateTimeUtc());
}

bool SessionQueues::send(Event &event, CachedSession *session)
{
    addCapabilities(event, session);
    const bool isOwn = !isBeside(event) && event.type != EventType::SessionEnd;
    if (isOwn && session && session->unreadableChanged)
        event.unreadable = session->unreadable;
    const bool hasTitle = addTitle(event, session);
    const bool safe = m_sink.send(event);
    if (!session)
        return safe;
    if (!safe) {
        if (event.capabilities)
            session->capabilities.reset(); // it comes again from the spool
        return false;
    }
    emit sent(event);
    if (!isOwn || (!event.tasks && !event.unreadable && !hasTitle))
        return true;
    if (event.tasks)
        session->tasksChanged = false;
    if (event.unreadable)
        session->unreadableChanged = false;
    if (hasTitle)
        session->titleChanged = false;
    m_cache.save(event.sessionKey());
    return true;
}

void SessionQueues::finish(const WorkPointer &work)
{
    const AgentEvent &read = work->read;
    Event &event = work->read.event;
    CachedSession *session = m_cache.find(work->key);
    bool safe = send(event, session);
    if (read.ownReports && session) {
        if (event.progress)
            session->progressedByHand(*event.progress, QDateTime::currentDateTimeUtc());
        else
            session->summarizedByMod(QDateTime::currentDateTimeUtc());
        m_cache.save(work->key);
    }
    if (event.type == EventType::TurnEnd && session) {
        // A turn without a prompt can end while that of the skill is still to end.
        const bool ofReport = session->isOfReport(event);
        if (session->reportAsked != Report::None && (ofReport || !session->reportTurn)) {
            if (const auto report = reportFrom(event, *session, read.reply)) {
                safe = m_sink.send(*report) && safe;
                if (report->progress) {
                    session->progressedByHand(*report->progress, QDateTime::currentDateTimeUtc());
                    // It ends its schedule when its work is done, or pauses it while a question
                    // waits for me or the work can only wait, and says so by leaving it out.
                    if (const int every = report->progress->everySeconds; every > 0)
                        session->progressSchedule.everySeconds = every;
                    else if (!session->progressSchedule.isOfMod)
                        session->progressSchedule.pause();
                }
            }
            // Also after a reply without any number, as when there is no work yet.
            if (session->reportAsked == Report::Progress)
                session->milestonesReadTo =
                    session->progressSchedule.isKnown() && !session->progressSchedule.isOfMod
                        ? session->tokens.readTo()
                        : -1;
            if (session->reportAsked == Report::Summary)
                session->summarizedByHand(QDateTime::currentDateTimeUtc());
            session->reportAsked = Report::None;
            m_cache.save(work->key);
        } else if (m_summaries && !ofReport) {
            m_summaries->consider(work->key, event);
        }
    }
    if (event.type == EventType::TurnEnd)
        lookForMilestone(*work);
    const bool isEnd = work->gone || work->isArchived;
    if (m_summaries && session && !isEnd)
        m_summaries->considerProgress(work->key);
    // Only now: until it is safe, the cache is all that knows of this end.
    if (isEnd && safe) {
        qCInfo(watcherLog).noquote()
            << event.sessionId.first(std::min<qsizetype>(event.sessionId.size(), 8))
            << (work->gone ? "has ended: its process is gone" : "has ended: it was archived");
        m_ends.insert(work->key, {event.time, work->gone, work->isArchived});
        forget(work->key);
    }
    if (!work->brokenOffAfter.isEmpty() && !safe && session) {
        session->openTurn = work->openTurn; // so that it is looked for again
        session->lastEventId = work->brokenOffAfter;
        m_cache.save(work->key);
    }
    end(work, safe);
}

void SessionQueues::end(const WorkPointer &work, bool safe)
{
    if (!safe)
        qCWarning(watcherLog) << "event" << work->read.event.id << "could not be queued";
    else if (!work->id.isEmpty() && work->read.event.type != EventType::ToolStart)
        m_handled(work->id);
    Queue &queue = m_queues[work->key];
    queue.busy = false;
    if (work->read.event.type == EventType::SessionEnd && queue.waiting.isEmpty())
        m_queues.remove(work->key);
    emit turnMoved(work->key);
    // From the event loop, so that a long queue does not become a deep stack.
    QMetaObject::invokeMethod(
        this,
        [this, key = work->key] {
            if (m_queues.contains(key))
                advance(key);
            if (isIdle())
                emit becameIdle();
        },
        Qt::QueuedConnection);
}

void SessionQueues::prune()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    m_cache.prune(now);
    m_throttle.prune(toTime(now));
    const Time old = toTime(now) - 24h;
    m_ends.removeIf([old](const auto &end) { return end->time < old; });
    emit processesChanged();
    const qint64 clock = m_clock.elapsed();
    m_queues.removeIf([clock](const auto &queue) {
        return !queue->busy && queue->waiting.isEmpty() && queue->lastUsed + kForgetQueueMs < clock;
    });
}

} // namespace highraven
