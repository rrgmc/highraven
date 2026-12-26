#include "watcher/SelectedSessions.h"

#include "platform/core/SteadyClock.h"
#include "platform/core/WallClock.h"
#include "protocol/Event.h"
#include "watcher/Agent.h"
#include "watcher/OutsideFiles.h"
#include "watcher/SessionCache.h"
#include "watcher/SessionQueues.h"
#include "watcher/TrackingPause.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>

#include <algorithm>
#include <utility>

namespace highraven
{

using std::chrono::milliseconds;

namespace
{

constexpr qint64 kLargest = 16 * 1024 * 1024; // they have half a megabyte
constexpr qsizetype kMaxNews = 200;           // as many as the collector keeps

milliseconds steadyNow()
{
    return std::chrono::duration_cast<milliseconds>(SteadyClock::now().time_since_epoch());
}

Time wallNow()
{
    return std::chrono::time_point_cast<milliseconds>(WallClock::now());
}

// The agent of a session that is in its desktop app, when that notes there what I select. Else
// null.
const Agent *notingAgent(const CachedSession *session)
{
    const Agent *agent = session && session->localLink && !session->localLink->isEmpty()
                             ? agentNamed(session->agent)
                             : nullptr;
    return agent && agent->notesSelections() ? agent : nullptr;
}

// What is no step of the session: it says something beside its work.
bool isBeside(const Event &event)
{
    switch (event.type) {
    case EventType::Summary:
    case EventType::ProgressReport:
    case EventType::Details:
    case EventType::PullRequestLink:
        return true;
    default:
        return false;
    }
}

} // namespace

std::optional<QByteArray> readAppFile(const QString &path)
{
    QFile file(path);
    if (!openShared(file) || file.size() > kLargest)
        return std::nullopt;
    return file.read(kLargest);
}

SelectedSessions::SelectedSessions(const AppPaths &paths, SessionCache &cache,
                                   SessionQueues &queues, const Options &options, QObject *parent)
    : QObject(parent), m_paths(paths), m_cache(cache), m_queues(queues), m_options(options)
{
    m_timer.setSingleShot(true);
    m_timer.callOnTimeout(this, &SelectedSessions::look);
}

SelectedSessions::~SelectedSessions() = default;

void SelectedSessions::start()
{
    if (!m_options.places)
        return;
    connect(&m_queues, &SessionQueues::sent, this, &SelectedSessions::follow);
    connect(&m_queues, &SessionQueues::processesChanged, this, &SelectedSessions::forgetEnded);
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys) {
        const CachedSession *session = m_cache.find(key);
        if (!notingAgent(session) || session->news.isEmpty())
            continue;
        Watch &watch = m_watches[key];
        watch.last = session->news.last();
        begin(watch, watch.last);
    }
    setTimer();
}

// What the collector makes of each event is in docs/collector.md, "Seen and unseen". One that is
// taken for news here and not there costs some looks, and nothing else.
void SelectedSessions::follow(const Event &event)
{
    const QString key = event.sessionKey();
    CachedSession *session = m_cache.find(key);
    if (isBeside(event) || !notingAgent(session))
        return;
    Watch &watch = m_watches[key];
    const QList<Time> before = session->news;
    const bool ofSession = event.subagentId.isEmpty();
    const auto acted = [&] {
        watch.acted = std::max(watch.acted, event.time);
        session->news.removeIf([&watch](Time at) { return at <= watch.acted; });
    };
    watch.last = std::max(watch.last, event.time);
    switch (event.type) {
    case EventType::TurnStart:
        if (!ofSession || event.forReport)
            break;
        watch.leftWork = false;
        if (!event.isOwnPrompt)
            acted();
        break;
    case EventType::TurnEnd:
        if (!ofSession || session->isOfReport(event))
            break;
        watch.leftWork = event.background || event.runningSubagents.value_or(0) > 0;
        if (event.stopReason == kStopCanceled)
            acted();
        else
            noteNews(*session, watch, event.time);
        break;
    case EventType::TurnError:
        noteNews(*session, watch, event.time);
        break;
    case EventType::InputRequired:
        watch.askedAt = event.time;
        watch.askedBy = event.subagentId;
        watch.askedTool = event.needs ? event.needs->tool : QString();
        noteNews(*session, watch, event.time);
        break;
    case EventType::ToolEnd: {
        if (!isSet(watch.askedAt) || event.subagentId != watch.askedBy)
            break;
        // The wait is over. When the tool that it was about has run, I have answered, so I have
        // seen what was there before too.
        const Time asked = std::exchange(watch.askedAt, kNoTime);
        const bool isAnswer = !watch.askedTool.isEmpty() && watch.askedTool == event.tool;
        session->news.removeIf(
            [asked, isAnswer](Time at) { return at == asked || (isAnswer && at < asked); });
        break;
    }
    case EventType::SubagentEnd:
        // The turn can have finished only now.
        if (watch.leftWork)
            noteNews(*session, watch, event.time);
        break;
    default:
        break;
    }
    if (session->news == before)
        return;
    m_cache.save(key);
    setTimer();
}

void SelectedSessions::noteNews(CachedSession &session, Watch &watch, Time at)
{
    // An event can come late.
    if (at <= watch.acted || wallNow() - at > m_options.end || session.news.contains(at))
        return;
    session.news.append(at);
    std::ranges::sort(session.news);
    if (session.news.size() > kMaxNews)
        session.news.removeFirst();
    begin(watch, at);
}

// The first looks come soon after something new.
void SelectedSessions::begin(Watch &watch, Time news) const
{
    const milliseconds now = steadyNow();
    watch.since = now - std::max(wallNow() - news, milliseconds(0));
    watch.next = now + m_options.least;
    watch.toFind = true; // the app can have another file of the session by now
}

void SelectedSessions::setTimer()
{
    if (m_looking)
        return;
    std::optional<milliseconds> next;
    for (auto it = m_watches.cbegin(); it != m_watches.cend(); ++it) {
        const CachedSession *session = m_cache.find(it.key());
        if (session && !session->news.isEmpty() && (!next || it->next < *next))
            next = it->next;
    }
    if (next)
        m_timer.start(std::max(*next - steadyNow(), milliseconds(0)));
    else
        m_timer.stop();
}

void SelectedSessions::look()
{
    const milliseconds now = steadyNow();
    const bool isPaused = isTrackingPaused(m_paths);
    QHash<QString, Job> jobs;
    for (auto it = m_watches.begin(); it != m_watches.end(); ++it) {
        CachedSession *session = m_cache.find(it.key());
        if (!session || session->news.isEmpty() || it->next > now)
            continue;
        const milliseconds age = now - it->since;
        if (age > m_options.end) {
            session->news.clear();
            m_cache.save(it.key());
            continue;
        }
        it->next = now + std::clamp(age / 20, m_options.least, m_options.most);
        const Agent *agent = notingAgent(session);
        if (isPaused || !agent)
            continue;
        jobs.insert(it.key(), {session->id, *session->localLink, agent,
                               std::exchange(it->toFind, false), it->files});
    }
    if (jobs.isEmpty()) {
        setTimer();
        return;
    }
    m_looking = true;
    m_aside.run(
        m_options.limit,
        [jobs, options = m_options] {
            QHash<QString, Files> found;
            for (auto job = jobs.cbegin(); job != jobs.cend(); ++job)
                found.insert(job.key(), lookAt(*job, options));
            return found;
        },
        [this, keys = QStringList(jobs.keys())](const std::optional<QHash<QString, Files>> &found) {
            looked(keys, found);
        });
}

// In another thread.
SelectedSessions::Files SelectedSessions::lookAt(const Job &job, const Options &options)
{
    QStringList paths = job.files.keys();
    if (job.toFind || paths.isEmpty())
        paths = job.agent->selectionFiles(options.places(*job.agent), job.link);
    Files files;
    for (const QString &path : std::as_const(paths)) {
        const QFileInfo info(path);
        if (!info.isFile())
            continue; // when none is left, they are looked for again
        File file = job.files.value(path);
        const qint64 written = info.lastModified().toMSecsSinceEpoch();
        if (file.written != written || file.size != info.size()) {
            file = {};
            const auto text = options.read(path);
            // The app can be writing it just now.
            const auto selection = text ? job.agent->selectionIn(*text) : std::nullopt;
            if (selection) {
                file.written = written;
                file.size = info.size();
                // What a session runs has the same link and another ID. And a time that is still to
                // come is wrong, also once it has come.
                if (selection->session == job.session && selection->at <= wallNow())
                    file.selected = selection->at;
            }
        }
        files.insert(path, file);
    }
    return files;
}

void SelectedSessions::looked(const QStringList &keys,
                              const std::optional<QHash<QString, Files>> &found)
{
    m_looking = false;
    for (const QString &key : keys) {
        const auto watch = m_watches.find(key);
        if (watch == m_watches.end())
            continue;
        if (!found) {
            watch->toFind = true;
            continue;
        }
        watch->files = found->value(key);
        tell(key, *watch);
    }
    setTimer();
}

// What is new after I selected the session stays so, and is looked for further.
void SelectedSessions::tell(const QString &key, const Watch &watch)
{
    CachedSession *session = m_cache.find(key);
    Time selected{};
    for (const File &file : watch.files)
        selected = std::max(selected, file.selected);
    if (!session || session->news.isEmpty() || selected <= session->news.first())
        return;
    const auto unseen = std::ranges::lower_bound(session->news, selected);
    const Time until = watch.last < selected ? watch.last : *(unseen - 1);
    // The time is that of sending it: when I selected the session stays here.
    if (!m_queues.sendSeen(key, until, wallNow()))
        return; // again after the next look
    session->news.erase(session->news.begin(), unseen);
    m_cache.save(key);
}

void SelectedSessions::forgetEnded()
{
    m_watches.removeIf([this](const auto &watch) { return !m_cache.contains(watch.key()); });
}

} // namespace highraven
