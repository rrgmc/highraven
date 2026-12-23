#pragma once

#include "platform/core/ChildProcess.h"
#include "protocol/Event.h"
#include "watcher/SessionCache.h"

#include <QList>
#include <QObject>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace highraven
{

class AppPaths;
class EventSink;
struct WatcherConfig;

// Writes the sessions' one-line summaries with `claude -p`: after a turn's end when a session is
// due (docs/watcher.md, "Automatic"), or by hand. A few at once, the rest wait, one for each
// session and never two for the same.
class Summaries : public QObject
{
    Q_OBJECT

public:
    struct Options {
        int together = 2;
        std::chrono::milliseconds limit = std::chrono::seconds(60);
        // For tests: in place of Watcher's own, without a session's variables.
        std::optional<QProcessEnvironment> environment;
    };

    // All of these must outlive it.
    Summaries(const AppPaths &paths, const WatcherConfig &config, SessionCache &cache,
              EventSink &sink, const Options &options, QObject *parent = nullptr);
    // Ends the calls that run.
    ~Summaries() override;

    // A turn ended, and its event went out. Does nothing when automatic summaries are off, or the
    // session is not due.
    void consider(const QString &key, const Event &turnEnd);

    // Writes one now, whatever the settings. `done` gets the summary, or why there is none. A dry
    // run sends nothing, and does not count as a try.
    using Done = std::function<void(const QString &summary, const QString &error)>;
    void write(const QString &key, bool dryRun, Done done);

    // The session ended, and nothing more is said of it: ends its call, or forgets the one that
    // waits. Call it once the session is out of the cache.
    void forget(const QString &key);

    // Ends the calls that run and forgets those that wait. They count as tried.
    void cancel();

    int running() const { return int(m_runs.size()); }
    int waiting() const { return int(m_waiting.size()); }
    QDateTime lastSent() const { return m_lastSent; }
    // Why the last call gave nothing; empty after one that did.
    QString lastError() const { return m_lastError; }

private:
    struct Job {
        QString key;
        Event event; // the summary's, all but its text and time
        bool byHand = false;
        bool dryRun = false;
        Done done; // never null
    };
    struct Run {
        Job job;
        qint64 changes = 0; // the session's, when it began
        std::unique_ptr<ChildProcess> process;
    };

    void startNext();
    void start(Job job);
    void finish(ChildProcess *process, const ChildResult &result);
    void send(const Run &run, const QString &summary);
    void fail(const Job &job, const QString &error);
    bool isRunning(const QString &key) const;

    const AppPaths &m_paths;
    QString m_folder;
    const WatcherConfig &m_config;
    SessionCache &m_cache;
    EventSink &m_sink;
    Options m_options;
    QList<Job> m_waiting;
    std::vector<Run> m_runs;
    QDateTime m_lastSent;
    QString m_lastError;
};

} // namespace highraven
