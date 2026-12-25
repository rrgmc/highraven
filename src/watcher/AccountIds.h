#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "watcher/FormatCheck.h"

#include <QElapsedTimer>
#include <QObject>
#include <QProcessEnvironment>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace highraven
{

struct AgentEvent;
struct WatcherConfig;

// Whose account a session runs under (docs/watcher.md, "Accounts"): an ID that is the same on
// every machine, and that says nothing by itself. The collector has the names.
//
// It is a hash of the email address and the organization that Claude Code says a config folder is
// signed in to. Where there is none of that, as with a key or another agent, the folder itself
// stands for the account, on this machine only.
class AccountIds : public QObject
{
    Q_OBJECT

public:
    struct Options {
        std::chrono::milliseconds limit = std::chrono::seconds(20);
        // How old an answer gets before a folder is asked for again: at a session's start, since
        // the user may have signed in to another account, and at any other event.
        std::chrono::milliseconds oldAtStart = std::chrono::minutes(1);
        std::chrono::milliseconds old = std::chrono::hours(1);
        // For tests: in place of Watcher's own, without a session's variables.
        std::optional<QProcessEnvironment> environment = {};
        // Whether Claude Code may be looked for when the config does not name it.
        bool mayLookForClaude = true;
    };

    struct Known {
        QString id;    // empty while it is not known
        QString place; // where it is signed in, for people: "~/.claude-work", "Claude Desktop"
        FormatCheck check{}; // whether the last answer could be read
    };

    // All of these must outlive it.
    AccountIds(const AppPaths &paths, const WatcherConfig &config, const Options &options,
               QObject *parent = nullptr);
    // Ends the calls that run.
    ~AccountIds() override;

    // Asks for the folders that have our hooks, so that the first events find the answers.
    void start();

    // Never waits: an event that comes before the answer goes without, and the next one has it.
    Known of(const AgentEvent &event);

    // Whether Claude Code may be run for that config folder of an agent.
    bool mayAsk(const QString &agent, const QString &configFolder);

    // A config folder that an agent's program may be run for: one that was chosen here, or the
    // usual one.
    struct Place {
        QString agent;
        QString given; // as the sessions name it; empty for the usual one
        QString id;    // of the account that it had last
    };
    QList<Place> places() const;
    // Which account that one has now. Asked anew where the agent can say, and then `done` gets an
    // empty ID when it does not. Else it is called at once.
    using Done = std::function<void(const Known &)>;
    void renew(const QString &agent, const QString &given, Done done);

signals:
    // The answer for a folder came, or why there is none.
    void answered();

private:
    struct Folder {
        QString agent;
        QString path;         // clean
        QString given;        // the same as the session names it; empty for the usual one
        bool isOurs = false;  // chosen here, or the usual one
        bool isAsked = false; // the same, and Claude Code can say
        QString place;
        QString id;
        FormatCheck check;
        std::unique_ptr<ChildProcess> call;
        QElapsedTimer since;       // the last call; not valid before the first
        std::vector<Done> waiting; // for the call that runs
    };

    Folder &folderOf(const QString &agent, const QString &configFolder);
    void ask(Folder &folder);
    void take(Folder &folder, const ChildResult &result);
    static void tell(Folder &folder, const QString &id);

    AppPaths m_paths;
    const WatcherConfig &m_config;
    Options m_options;
    std::unordered_map<std::string, Folder> m_folders; // by agent and path; they never move
};

// The ID of an account, whatever the machine.
QString accountId(const QString &agent, const QString &email, const QString &organization);

} // namespace highraven
