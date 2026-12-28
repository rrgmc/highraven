#include "watcher/Summaries.h"

#include "platform/core/AppPaths.h"
#include "platform/core/SessionVariables.h"
#include "watcher/AgentSetup.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/ClaudeProgram.h"
#include "watcher/EventSink.h"
#include "watcher/Log.h"
#include "watcher/ProgressText.h"
#include "watcher/Text.h"
#include "watcher/TrackingPause.h"
#include "watcher/WatcherConfig.h"

#include <QDir>
#include <QJsonDocument>
#include <QUuid>

#include <algorithm>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

const QString kEnded = QStringLiteral("the session has ended");

QString whyNothing(const ChildResult &result, std::chrono::milliseconds limit)
{
    QString error;
    switch (result.end) {
    case ChildResult::End::TimedOut:
        error = u"claude took longer than %1 s"_s.arg(
            std::chrono::duration_cast<std::chrono::seconds>(limit).count());
        break;
    case ChildResult::End::NotStarted:
        error = u"claude could not be started"_s;
        break;
    case ChildResult::End::Exited:
        error = result.exitCode == 0 ? u"claude wrote nothing"_s
                                     : u"claude ended with %1"_s.arg(result.exitCode);
        break;
    default:
        error = u"claude crashed"_s;
    }
    if (const QString said = shortened(summaryIn(result.errorOutput).section(u'\n', 0, 0), 200);
        !said.isEmpty())
        error += u": "_s + said;
    return error;
}

QString nameOf(Report kind)
{
    return kind == Report::Progress ? u"progress"_s : u"summary"_s;
}

// The event of a report that no turn's end brings with it.
Event eventFor(const CachedSession &session, const QString &machine, Report kind)
{
    Event event;
    event.id = u"%1-auto-%2"_s.arg(QUuid::createUuid().toString(QUuid::Id128), nameOf(kind));
    event.agent = session.agent;
    event.machine = machine;
    event.accountId = session.accountId;
    event.accountPlace = session.accountPlace;
    event.sessionId = session.id;
    event.cwd = session.folder;
    return event;
}

} // namespace

Summaries::Summaries(const AppPaths &paths, const WatcherConfig &config, SessionCache &cache,
                     EventSink &sink, const Options &options, QObject *parent)
    : QObject(parent),
      m_paths(paths),
      m_folder(paths.dataFolder(App::Watcher)),
      m_config(config),
      m_cache(cache),
      m_sink(sink),
      m_options(options)
{
    m_laterProgress.setSingleShot(true);
    connect(&m_laterProgress, &QTimer::timeout, this, qOverload<>(&Summaries::considerProgress));
}

Summaries::~Summaries() = default;

void Summaries::consider(const QString &key, const Event &turnEnd)
{
    const CachedSession *session = m_cache.find(key);
    if (!m_config.summaries.automatic || !session ||
        !session->isSummaryDue(m_config.summaries.interval, QDateTime::currentDateTimeUtc()))
        return;
    Job job;
    job.key = key;
    job.done = [](const QString &, const QString &) {};
    job.event.id = turnEnd.id.section(u'-', 0, 0) + u"-auto-summary"_s;
    job.event.agent = turnEnd.agent;
    job.event.nativeEvent = turnEnd.nativeEvent;
    job.event.machine = turnEnd.machine;
    job.event.accountId = turnEnd.accountId;
    job.event.accountPlace = turnEnd.accountPlace;
    job.event.sessionId = turnEnd.sessionId;
    job.event.cwd = turnEnd.cwd;
    job.event.project = turnEnd.project;
    // The newer turn's end takes the place of one that still waits.
    m_waiting.removeIf([&key](const Job &other) {
        return other.key == key && other.kind == Report::Summary && !other.byHand;
    });
    m_waiting.append(job);
    startNext();
}

void Summaries::considerProgress(const QString &key)
{
    const CachedSession *session = m_cache.find(key);
    if (!m_config.progress.automatic || !session || isTrackingPaused(m_paths))
        return;
    const auto left =
        session->untilProgress(m_config.progressInterval(), QDateTime::currentDateTimeUtc());
    if (!left)
        return;
    if (left->count() > 0) {
        if (!m_laterProgress.isActive() || m_laterProgress.remainingTimeAsDuration() > *left)
            m_laterProgress.start(*left);
        return;
    }
    const bool waits = std::any_of(m_waiting.cbegin(), m_waiting.cend(), [&key](const Job &job) {
        return job.key == key && job.kind == Report::Progress;
    });
    if (waits) // it reads what there is once it starts
        return;
    Job job;
    job.key = key;
    job.kind = Report::Progress;
    job.done = [](const QString &, const QString &) {};
    job.event = eventFor(*session, m_config.machine, job.kind);
    m_waiting.append(job);
    startNext();
}

void Summaries::considerProgress()
{
    m_laterProgress.stop();
    const QStringList keys = m_cache.keys();
    for (const QString &key : keys)
        considerProgress(key);
}

void Summaries::write(const QString &key, Report kind, bool dryRun, Done done)
{
    const CachedSession *session = m_cache.find(key);
    if (!session || !(session->hasSomethingToSummarize() ||
                      (kind == Report::Progress && !session->tasks.isEmpty()))) {
        done({}, u"nothing is known here of that session's prompts and replies"_s);
        return;
    }
    const auto isSame = [&](const Job &job) { return job.key == key && job.kind == kind; };
    if (std::any_of(m_waiting.cbegin(), m_waiting.cend(), isSame) ||
        std::any_of(m_runs.cbegin(), m_runs.cend(),
                    [&](const Run &run) { return isSame(run.job); })) {
        done({}, u"a %1 of that session is being written already"_s.arg(
                     kind == Report::Progress ? u"progress report"_s : u"summary"_s));
        return;
    }
    Job job;
    job.key = key;
    job.kind = kind;
    job.byHand = true;
    job.dryRun = dryRun;
    job.done = std::move(done);
    job.event = eventFor(*session, m_config.machine, kind);
    m_waiting.prepend(job);
    startNext();
}

void Summaries::forget(const QString &key)
{
    for (qsizetype i = m_waiting.size(); i-- > 0;) {
        if (m_waiting[i].key == key)
            m_waiting.takeAt(i).done({}, kEnded);
    }
    for (const Run &run : m_runs) {
        if (run.job.key == key)
            run.process->cancel(); // finish() does the rest
    }
}

void Summaries::cancel()
{
    m_laterProgress.stop();
    QList<Job> jobs = std::exchange(m_waiting, {});
    for (Run &run : std::exchange(m_runs, {})) { // which ends them
        run.process.reset();
        jobs.append(run.job);
    }
    for (const Job &job : std::as_const(jobs))
        job.done({}, u"the collector is stopping"_s);
}

bool Summaries::isRunning(const QString &key) const
{
    return std::any_of(m_runs.cbegin(), m_runs.cend(),
                       [&key](const Run &run) { return run.job.key == key; });
}

bool Summaries::isDue(const Job &job, const CachedSession &session, const QDateTime &now) const
{
    if (job.byHand)
        return true;
    if (job.kind == Report::Progress)
        return session.untilProgress(m_config.progressInterval(), now) ==
               std::chrono::milliseconds(0);
    return session.isSummaryDue(m_config.summaries.interval, now);
}

void Summaries::startNext()
{
    while (running() < m_options.together) {
        const auto next = std::find_if(m_waiting.cbegin(), m_waiting.cend(),
                                       [this](const Job &job) { return !isRunning(job.key); });
        if (next == m_waiting.cend())
            return;
        start(m_waiting.takeAt(next - m_waiting.cbegin()));
    }
}

void Summaries::start(Job job)
{
    CachedSession *session = m_cache.find(job.key);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    // While it waited the session can have ended, or got a report some other way.
    if (!session || !isDue(job, *session, now)) {
        job.done({}, kEnded);
        return;
    }
    // Before the call, so that one which fails, or is cut off, is not made again and again.
    if (!job.dryRun) {
        if (job.kind == Report::Progress) {
            session->progressTried = now;
            session->progressChanged = false; // what comes from now on is for the next one
        } else {
            session->summaryTried = now;
        }
        m_cache.save(job.key);
    }
    const QProcessEnvironment environment =
        m_options.environment ? *m_options.environment : environmentWithoutSession();
    QString error;
    const QString program = findClaude(m_config.summaries.claude, environment, &error);
    std::optional<ChildCommand> command;
    if (const QString folder = session->configFolder;
        session->agent == claudeAgent().name() && !folder.isEmpty() &&
        !isChosenFolder(m_paths, {session->agent, folder}))
        error =
            u"its config folder %1 does not have our hooks"_s.arg(QDir::toNativeSeparators(folder));
    else if (!program.isEmpty())
        command = (job.kind == Report::Progress ? progressCommand : summaryCommand)(
            program, m_config.summaries.model, *session, environment, &error);
    if (!command) {
        fail(job, error);
        return;
    }
    command->folder = m_folder; // where no project's instructions are found
    command->limit = m_options.limit;
    auto process = std::make_unique<ChildProcess>();
    connect(
        process.get(), &ChildProcess::finished, this,
        [this, process = process.get()](const ChildResult &result) { finish(process, result); });
    process->start(*command);
    m_runs.push_back({std::move(job), session->changes, now, std::move(process)});
}

void Summaries::finish(ChildProcess *process, const ChildResult &result)
{
    const auto found = std::find_if(m_runs.begin(), m_runs.end(), [process](const Run &run) {
        return run.process.get() == process;
    });
    if (found == m_runs.end())
        return;
    Run run = std::move(*found);
    m_runs.erase(found);
    run.process.release()->deleteLater(); // this is its own signal

    if (m_cache.find(run.job.key))
        take(run, result);
    else
        run.job.done({}, kEnded);
    startNext();
}

void Summaries::take(const Run &run, const ChildResult &result)
{
    const Job &job = run.job;
    // Also of a progress report, so that an answer of nothing is known as one of either kind.
    QString text = result.succeeded() ? summaryIn(result.output) : QString();
    if (text.isEmpty()) {
        fail(job, whyNothing(result, m_options.limit));
        return;
    }
    Event event = job.event;
    if (job.kind == Report::Progress) {
        event.type = EventType::ProgressReport;
        event.progress = progressIn(QString::fromUtf8(result.output));
        if (!event.progress) { // no failure: not every session has work that can be measured
            m_progress.lastError.clear();
            job.done({}, u"claude found no work there whose progress can be told"_s);
            return;
        }
        event.progress->everySeconds = 0; // only a schedule of the session's own is one
        text = QString::fromUtf8(
            QJsonDocument(event.progress->toJson()).toJson(QJsonDocument::Compact));
    } else {
        event.type = EventType::Summary;
        event.summary = text;
        event.summarySource = SummarySource::Auto;
    }
    if (job.dryRun)
        job.done(text, {});
    else
        send(run, std::move(event), text);
}

void Summaries::send(const Run &run, Event event, const QString &text)
{
    const Job &job = run.job;
    CachedSession *session = m_cache.find(job.key); // finish() saw that it is there
    const QDateTime now = QDateTime::currentDateTimeUtc();
    // How far it was when the call read it: what I asked since then makes that out of date.
    const QDateTime &time = job.kind == Report::Progress ? run.began : now;
    event.time = Time(std::chrono::milliseconds(time.toMSecsSinceEpoch()));
    if (!m_sink.send(event)) {
        fail(job, u"the %1 could not be queued"_s.arg(nameOf(job.kind)));
        return;
    }
    if (job.kind == Report::Progress)
        session->progressed(*event.progress, now);
    else
        session->summarized(run.changes, now);
    m_cache.save(job.key);
    (job.kind == Report::Progress ? m_progress : m_summary) = {now, {}};
    job.done(text, {});
}

void Summaries::fail(const Job &job, const QString &error)
{
    (job.kind == Report::Progress ? m_progress : m_summary).lastError = error;
    qCWarning(watcherLog).noquote() << u"no %1:"_s.arg(nameOf(job.kind)) << error;
    job.done({}, error);
}

} // namespace highraven
