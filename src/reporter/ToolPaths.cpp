#include "reporter/ToolPaths.h"

#include "reporter/GitRepository.h"
#include "reporter/ShellCommand.h"
#include "reporter/ToolCall.h"

#include <QDir>

#include <algorithm>
#include <functional>
#include <utility>

namespace highraven
{

namespace
{

// The folder that cd or Set-Location goes to, or empty when the arguments do not say.
QString changedTo(const QStringList &arguments)
{
    for (const QString &argument : arguments) {
        const QString name = argument.toLower();
        if (name == u"-path" || name == u"-literalpath")
            continue;
        if (argument.startsWith(u'-'))
            return {}; // cd -, or an option that is not known here
        QString folder = argument;
        while (folder.endsWith(u')') || folder.endsWith(u'}'))
            folder.chop(1); // the end of (cd folder)
        return folder;
    }
    return {};
}

// The server of a path like //server/share, in small letters, or empty.
QString serverOf(const QString &path)
{
    return path.startsWith(QLatin1StringView("//")) ? path.section(u'/', 2, 2).toLower()
                                                    : QString();
}

// Whether git makes or sends commits with this. What only prepares one is followed by it.
bool isCommitting(const QString &gitCommand)
{
    static const QStringList commands{
        QStringLiteral("commit"),      QStringLiteral("push"),   QStringLiteral("merge"),
        QStringLiteral("rebase"),      QStringLiteral("revert"), QStringLiteral("am"),
        QStringLiteral("cherry-pick"),
    };
    return commands.contains(gitCommand);
}

struct CommandFolders {
    QStringList visited;
    QStringList committed;
};

CommandFolders foldersOfCommand(const QString &command, const QString &folder)
{
    CommandFolders folders;
    QString current = folder;
    for (QStringList words : splitCommand(command)) {
        QString name = commandName(words.takeFirst());
        if (name.isEmpty() && !words.isEmpty())
            name = commandName(words.takeFirst()); // ( cd folder )
        if (name == u"cd" || name == u"chdir" || name == u"set-location" || name == u"sl") {
            const QString path = resolvedPath(changedTo(words), current);
            if (path.isEmpty())
                return folders;
            folders.visited.append(path);
            current = path;
        } else if (name == u"git") {
            QString start = current;
            qsizetype i = 0;
            for (; i < words.size() && words[i].startsWith(u'-'); ++i) {
                if (words[i] == QLatin1StringView("-c")) {
                    ++i; // its value
                } else if (words[i] == QLatin1StringView("-C")) {
                    const QString path = resolvedPath(words.value(++i), start);
                    if (path.isEmpty())
                        return folders;
                    folders.visited.append(path);
                    start = path; // git -C a -C b is a/b
                }
            }
            if (isCommitting(words.value(i)))
                folders.committed.append(start);
        }
    }
    return folders;
}

bool holds(const QStringList &repositories, const QString &repository)
{
    return repositories.contains(repository, Qt::CaseInsensitive);
}

// The repositories that a call edits or commits in.
QStringList workedRepositories(const ToolCall &call, const QString &folder,
                               const std::function<QString(const QString &)> &repositoryAt)
{
    QStringList places = committedFolders(call.command, folder);
    if (call.isWork && call.paths.isEmpty())
        places.append(folder);
    if (call.isWork) {
        for (const QString &path : call.paths)
            places.append(resolvedPath(path, folder));
    }
    QStringList repositories;
    for (const QString &place : std::as_const(places)) {
        if (!place.isEmpty())
            repositories.append(repositoryAt(place));
    }
    return repositories;
}

} // namespace

QString resolvedPath(const QString &path, const QString &base)
{
    QString result = path.trimmed();
    static const QString shell = QStringLiteral("$%`*?\n\r");
    if (result.isEmpty() || result.contains(QLatin1StringView("://")) ||
        std::any_of(result.cbegin(), result.cend(),
                    [](QChar c) { return c.isNull() || shell.contains(c); }))
        return {};
    if (result.startsWith(u'~')) {
        if (result.size() > 1 && result[1] != u'/' && result[1] != u'\\')
            return {}; // another user's
        result = QDir::homePath() + result.sliced(1);
    }
    result = nativePath(result, base);
    if (!QDir::isAbsolutePath(result)) {
        if (!QDir::isAbsolutePath(base))
            return {};
        result = base + u'/' + result;
    }
    return QDir::cleanPath(result);
}

QStringList commandFolders(const QString &command, const QString &folder)
{
    return foldersOfCommand(command, folder).visited;
}

QStringList committedFolders(const QString &command, const QString &folder)
{
    return foldersOfCommand(command, folder).committed;
}

QStringList toolPaths(const ToolCall &call, const QString &folder)
{
    QStringList paths;
    for (const QString &given : call.paths) {
        const QString path = resolvedPath(given, folder);
        if (!path.isEmpty())
            paths.append(path);
    }
    return paths + commandFolders(call.command, folder);
}

QStringList touchedRepositories(const ToolCall &call, const QString &folder,
                                const QStringList &known)
{
    QStringList repositories;
    if (!QDir::isAbsolutePath(folder))
        return repositories;
    const QString here = QDir::cleanPath(folder);
    // A text that the session read may name any server. Only to look there would wait for it, and
    // sign in to it on Windows. The server that the session works on is another matter.
    const auto repositoryAt = [&here](const QString &path) {
        const bool isElsewhere = !serverOf(path).isEmpty() && serverOf(path) != serverOf(here);
        return isElsewhere ? QString() : repositoryOf(path);
    };
    const QStringList worked = workedRepositories(call, here, repositoryAt);
    const auto isOnlySeen = [&](const QString &repository) {
        if (holds(known, repository) || holds(worked, repository) || !isWorktree(repository))
            return false;
        const QStringList others = known + repositories;
        return std::any_of(others.begin(), others.end(), [&repository](const QString &other) {
            return isSameRepository(repository, other);
        });
    };
    for (const QString &path : QStringList{here} + toolPaths(call, here)) {
        const QString repository = repositoryAt(path);
        if (!repository.isEmpty() && !holds(repositories, repository) && !isOnlySeen(repository))
            repositories.append(repository);
    }
    return repositories;
}

} // namespace highraven
