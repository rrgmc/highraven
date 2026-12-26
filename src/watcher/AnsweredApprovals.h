#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "protocol/Event.h"

#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcessEnvironment>
#include <QSet>
#include <QString>
#include <QTimer>

#include <chrono>
#include <map>
#include <memory>
#include <optional>

namespace highraven
{

class AccountIds;
class SessionCache;
class SessionQueues;
enum class ListedSession;
struct WatcherConfig;

// Says that a session works again once I approved its tool, where the agent's hooks say nothing
// until that tool has ended, and its program lists what its sessions do (docs/watcher.md, "An
// approval that was given"). It asks only while an approval is open, and ever less often. A session
// with our mod in it says it by itself, and then the list is only for news that got lost.
class AnsweredApprovals : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds first{300}; // the dialog can come a moment after its hook
        // After each look, a tenth of the wait so far, between these.
        std::chrono::milliseconds least{1000};
        std::chrono::milliseconds most{15000};
        // It has to work for that long: between two approvals it seems to for a moment.
        std::chrono::milliseconds settle{500};
        // A wait that the list has not shown by then is one that it does not tell of.
        std::chrono::milliseconds giveUp{60000};
        std::chrono::milliseconds limit{5000}; // of one look
        // For tests: in place of Watcher's own, without a session's variables.
        std::optional<QProcessEnvironment> environment = {};
    };

    // All of these must outlive it.
    AnsweredApprovals(const AppPaths &paths, const WatcherConfig &config, SessionCache &cache,
                      SessionQueues &queues, AccountIds &accounts, const Options &options,
                      QObject *parent = nullptr);
    // Ends the calls that run.
    ~AnsweredApprovals() override;

private:
    // An agent's config folder, whose sessions are listed together.
    struct Place {
        QString agent;
        QString configFolder;
        friend auto operator<=>(const Place &, const Place &) = default;
    };
    struct Wait {
        Place place;
        QString event; // the last one of the session
        QString subagentId;
        qint64 since = 0;
        qint64 next = 0;
        bool mayLook = false; // else only the session itself can tell
        bool wasListed = false;
        std::optional<QDateTime> worksSince;
        std::optional<QDateTime> toldWorksSince; // the same, by the session itself
        qint64 told = -1;                        // when it last said something, or -1
        int failures = 0;                        // in a row
    };
    struct Call {
        std::unique_ptr<ChildProcess> process;
        qint64 since = 0;
    };

    void follow(const Event &event);
    void refresh(const QString &key);
    void hear(const QString &key, ListedSession state, const QDateTime &at);
    void lookAtAll();
    bool look(const Place &place);
    void looked(const Place &place, const ChildResult &result);
    void setTimer();

    AppPaths m_paths;
    const WatcherConfig &m_config;
    SessionCache &m_cache;
    SessionQueues &m_queues;
    AccountIds &m_accounts;
    Options m_options;
    QHash<QString, Wait> m_waits; // by the session's key
    QSet<QString> m_toldToWait;   // the sessions that last said so: that can come before the hook
    std::map<Place, Call> m_calls;
    QElapsedTimer m_clock;
    QTimer m_timer;
};

} // namespace highraven
