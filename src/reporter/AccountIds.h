#pragma once

#include "platform/core/AppPaths.h"
#include "platform/core/ChildProcess.h"
#include "reporter/FormatCheck.h"

#include <QElapsedTimer>
#include <QObject>
#include <QProcessEnvironment>

#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace highraven
{

struct AgentEvent;
struct ReporterConfig;

// Whose account a session runs under (docs/reporter.md, "Accounts"): an ID that is the same on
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
        // For tests: in place of Reporter's own, without a session's variables.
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
    AccountIds(const AppPaths &paths, const ReporterConfig &config, const Options &options,
               QObject *parent = nullptr);
    // Ends the calls that run.
    ~AccountIds() override;

    // Asks for the folders that have our hooks, so that the first events find the answers.
    void start();

    // Never waits: an event that comes before the answer goes without, and the next one has it.
    Known of(const AgentEvent &event);

signals:
    // The answer for a folder came, or why there is none.
    void answered();

private:
    struct Folder {
        QString path;         // clean
        QString given;        // the same as the session names it; empty for the usual one
        bool isAsked = false; // Claude Code can say, and it has our hooks
        QString place;
        QString id;
        FormatCheck check;
        std::unique_ptr<ChildProcess> call;
        QElapsedTimer since; // the last call; not valid before the first
    };

    Folder &folderOf(const QString &agent, const QString &configFolder);
    void ask(Folder &folder);
    void take(Folder &folder, const ChildResult &result);

    AppPaths m_paths;
    const ReporterConfig &m_config;
    Options m_options;
    std::unordered_map<std::string, Folder> m_folders; // by agent and path; they never move
};

// The ID of an account, whatever the machine.
QString accountId(const QString &agent, const QString &email, const QString &organization);

} // namespace highraven
