#pragma once

#include "platform/core/ProcessIdentity.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>

#include <chrono>
#include <functional>
#include <memory>

namespace highraven
{

class ProcessWatch;
class SessionCache;
class SessionQueues;

// Ends the sessions whose agent is gone without a word: killed, crashed, or one that never says so
// (docs/reporter.md, "When the process ends"). It watches the process of every session in the
// cache, where the agent's adapter knows one.
class Liveness : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // For what the agent still said at its end, the end itself above all.
        std::chrono::milliseconds settle{3000};
        // Until an end that could not be queued is tried again.
        std::chrono::milliseconds again{60000};
    };
    // Calls back once all that the hooks have handed over by now is in the queues.
    using AfterEvents = std::function<void(std::function<void()>)>;

    // `cache` and `queues` must outlive it.
    Liveness(SessionCache &cache, SessionQueues &queues, std::unique_ptr<ProcessWatch> watch,
             AfterEvents afterEvents, const Options &options, QObject *parent = nullptr);
    ~Liveness() override;

    // With the sessions from before a restart.
    void start();

private:
    struct Gone {
        QDateTime at;       // or when that was noticed
        bool known = false; // whether it is the time of the end
    };

    void follow();
    void processEnded(const ProcessIdentity &process, const QDateTime &at);
    void endSessions(const ProcessIdentity &process);

    SessionCache &m_cache;
    SessionQueues &m_queues;
    std::unique_ptr<ProcessWatch> m_watch;
    AfterEvents m_afterEvents;
    Options m_options;
    QSet<ProcessIdentity> m_processes; // of the cache's sessions
    QHash<ProcessIdentity, Gone> m_gone;
    QTimer m_again;
};

} // namespace highraven
