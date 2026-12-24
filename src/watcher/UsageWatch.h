#pragma once

#include "platform/core/ChildProcess.h"
#include "protocol/Usage.h"
#include "watcher/FormatCheck.h"

#include <QJsonArray>
#include <QObject>
#include <QProcessEnvironment>
#include <QTimer>

#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>

namespace highraven
{

class AccountIds;
class Agent;
class AppPaths;
struct Event;
struct UsageAnswer;
struct WatcherConfig;

// Asks the agents' own programs how much of each account's plan is used (docs/watcher.md, "Account
// usage"): only for the accounts whose sessions are at work here, one at a time, and never while
// anything waits for it.
class UsageWatch : public QObject
{
    Q_OBJECT

public:
    struct Options {
        // How long after its last event an account counts as in use.
        std::chrono::milliseconds inUse = std::chrono::minutes(30);
        // Between two calls for an account, whatever the reason.
        std::chrono::milliseconds least = std::chrono::minutes(1);
        // After a limit started again.
        std::chrono::milliseconds afterReset = std::chrono::minutes(1);
        // The longest pause after calls that failed.
        std::chrono::milliseconds longest = std::chrono::hours(1);
        // For tests: in place of Watcher's own, without a session's variables.
        std::optional<QProcessEnvironment> environment = {};
        // Whether an agent's program may be looked for when the config does not name it.
        bool mayLookForPrograms = true;
        std::function<Time()> clock = {}; // the system's when empty
    };

    // All of these must outlive it.
    UsageWatch(const AppPaths &paths, const WatcherConfig &config, AccountIds &accounts,
               const Options &options, QObject *parent = nullptr);
    // Ends the call that runs.
    ~UsageWatch() override;

    // An event of a session went out.
    void note(const Event &event);
    // The config says something else now. Turned off, it ends the call that runs.
    void followConfig();
    // Asks nothing more.
    void stop();

    // [{"agent": "Claude Code", "place": …, "read": <time>, "error": …}], never the numbers.
    QJsonArray status() const;

signals:
    void taken(const highraven::UsageReading &reading);
    // Whether the answer could be read.
    void checked(const QString &agent, const highraven::FormatCheck &check);

private:
    struct Key {
        QString agent;
        QString accountId;
        auto operator<=>(const Key &) const = default;
    };
    struct Account {
        QString place;
        Time used{};  // its last event
        Time asked{}; // the last call; kNoTime before the first
        int failures = 0;
        bool isHurried = false;            // a turn failed because of a limit
        std::optional<UsageReading> good{}; // the last answer that was one
        QString error{};
    };

    Time now() const { return m_options.clock(); }
    Time dueAt(const Account &account, Time now) const;
    bool mayAsk(const QString &agent) const;
    void schedule();
    void look();
    void ask(const Key &key, const QString &folder);
    void run(const QString &folder);
    void finish(const UsageAnswer &answer);
    // Without an answer, and without a reading: it is not known whose it would be.
    void fail(const QString &why);
    void countFailure(Account &account, const QString &why);

    const AppPaths &m_paths;
    const WatcherConfig &m_config;
    AccountIds &m_accountIds;
    Options m_options;
    std::map<Key, Account> m_accounts;
    std::optional<Key> m_asking; // whose turn it is
    std::unique_ptr<ChildProcess> m_call;
    int m_turn = 0; // of the call, so that an answer of one that was given up counts no more
    bool m_isStopped = false;
    QTimer m_timer;
};

} // namespace highraven
