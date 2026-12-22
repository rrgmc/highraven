#include "watcher/Summaries.h"

#include "platform/core/AppPaths.h"
#include "platform/core/SessionVariables.h"
#include "watcher/AgentSetup.h"
#include "watcher/ClaudeAdapter.h"
#include "watcher/ClaudeProgram.h"
#include "watcher/EventSink.h"
#include "watcher/Log.h"
#include "watcher/Text.h"
#include "watcher/WatcherConfig.h"

#include <QDir>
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
    if (const QString said = shortened(summaryIn(result.errorOutput), 200); !said.isEmpty())
        error += u": "_s + said;
    return error;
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
    m_waiting.removeIf([&key](const Job &other) { return other.key == key && !other.byHand; });
    m_waiting.append(job);
    startNext();
}

void Summaries::write(const QString &key, bool dryRun, Done done)
{
    const CachedSession *session = m_cache.find(key);
    if (!session || !session->hasSomethingToSummarize()) {
        done({}, u"nothing is known here of that session's prompts and replies"_s);
        return;
    }
    const bool waits = std::any_of(m_waiting.cbegin(), m_waiting.cend(),
                                   [&key](const Job &job) { return job.key == key; });
    if (waits || isRunning(key)) {
        done({}, u"a summary of that session is being written already"_s);
        return;
    }
    Job job;
    job.key = key;
    job.byHand = true;
    job.dryRun = dryRun;
    job.done = std::move(done);
    job.event.id = QUuid::createUuid().toString(QUuid::Id128) + u"-auto-summary"_s;
    job.event.agent = session->agent;
    job.event.machine = m_config.machine;
    job.event.accountId = session->accountId;
    job.event.accountPlace = session->accountPlace;
    job.event.sessionId = session->id;
    job.event.cwd = session->folder;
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
    // While it waited the session can have ended, or got a summary some other way.
    if (!session || (!job.byHand && !session->isSummaryDue(m_config.summaries.interval, now))) {
        job.done({}, kEnded);
        return;
    }
    // Before the call, so that one which fails, or is cut off, is not made again and again.
    if (!job.dryRun) {
        session->summaryTried = now;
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
        command = summaryCommand(program, m_config.summaries.model, *session, environment, &error);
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
    m_runs.push_back({std::move(job), session->changes, std::move(process)});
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

    if (!m_cache.find(run.job.key)) {
        run.job.done({}, kEnded);
        startNext();
        return;
    }
    const QString summary = result.succeeded() ? summaryIn(result.output) : QString();
    if (summary.isEmpty())
        fail(run.job, whyNothing(result, m_options.limit));
    else if (run.job.dryRun)
        run.job.done(summary, {});
    else
        send(run, summary);
    startNext();
}

void Summaries::send(const Run &run, const QString &summary)
{
    m_lastError.clear();
    CachedSession *session = m_cache.find(run.job.key); // finish() saw that it is there
    const QDateTime now = QDateTime::currentDateTimeUtc();
    Event event = run.job.event;
    event.type = EventType::Summary;
    event.time = Time(std::chrono::milliseconds(now.toMSecsSinceEpoch()));
    event.summary = summary;
    event.summarySource = SummarySource::Auto;
    if (!m_sink.send(event)) {
        fail(run.job, u"the summary could not be queued"_s);
        return;
    }
    session->summarized(run.changes, now);
    m_cache.save(run.job.key);
    m_lastSent = now;
    run.job.done(summary, {});
}

void Summaries::fail(const Job &job, const QString &error)
{
    m_lastError = error;
    qCWarning(watcherLog).noquote() << "no summary:" << error;
    job.done({}, error);
}

} // namespace highraven
