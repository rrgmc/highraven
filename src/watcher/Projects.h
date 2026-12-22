#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>

#include <chrono>
#include <functional>
#include <optional>

namespace highraven
{

class AppPaths;

// Which project a folder belongs to.
struct Project {
    QString name;       // example/shop, or a folder's name; empty when it is not known now
    QString repository; // github.com/example/shop; empty without a remote that has one

    friend bool operator==(const Project &, const Project &) = default;
};

// The last two parts of a git remote in any of its forms, or empty.
QString projectFromRemote(const QString &url);
// The whole name of a remote, with its host: no scheme, no user or password, no .git. An http port
// stays, an ssh port goes. Empty for a remote on this machine.
QString repositoryFromRemote(const QString &url);
// The name of a folder that has no remote: its repository's, for a worktree the main one's, else
// its own. Below <folder>/.claude/worktrees it is <folder>'s.
QString projectFromFolder(const QString &folder);

// Asks git for the remote "origin" of a folder, for 2 s at most, which blocks. Gives an empty text
// when there is none, and nothing when git did not answer.
std::optional<QString> askForRemote(const QString &folder);
// The same, waiting for git for limit at most.
std::optional<QString> askForRemoteWithin(const QString &folder, std::chrono::milliseconds limit);

// The projects of the folders that sessions work in, kept in projects.json. Most events then need
// no git, and a git that fails does not move a session to another project.
class Projects
{
public:
    using AskForRemote = std::function<std::optional<QString>(const QString &folder)>;

    explicit Projects(const AppPaths &paths, AskForRemote ask = askForRemote);

    // The project of a folder. Asks git when it has to, which blocks.
    Project of(const QString &folder, const QDateTime &now = QDateTime::currentDateTimeUtc());

    // The two halves of of(), for a caller that asks git in another thread. known() gives nothing
    // when git has to be asked; remember() takes its answer, as AskForRemote gives it.
    std::optional<Project> known(const QString &folder, const QDateTime &now);
    Project remember(const QString &folder, const std::optional<QString> &remote,
                     const QDateTime &now);

private:
    // A folder whose remote was found.
    struct Entry {
        Project project;
        QDateTime checked; // when git last said so
        QDateTime used;
    };
    // A folder for which git had no remote, or no answer. Not worth a file.
    struct Other {
        Project project;
        QDateTime until;
    };

    void load();
    void save(const QDateTime &now);

    QString m_file;
    AskForRemote m_ask;
    QHash<QString, Entry> m_entries;
    QHash<QString, Other> m_others;
};

} // namespace highraven
