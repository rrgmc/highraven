#include "reporter/ToolPaths.h"

#include "reporter/GitRepository.h"
#include "reporter/ShellCommand.h"
#include "reporter/ToolCall.h"

#include <QDir>

#include <algorithm>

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
    QStringList folders;
    QString current = folder;
    for (QStringList words : splitCommand(command)) {
        QString name = commandName(words.takeFirst());
        if (name.isEmpty() && !words.isEmpty())
            name = commandName(words.takeFirst()); // ( cd folder )
        if (name == u"cd" || name == u"chdir" || name == u"set-location" || name == u"sl") {
            const QString path = resolvedPath(changedTo(words), current);
            if (path.isEmpty())
                return folders;
            folders.append(path);
            current = path;
        } else if (name == u"git") {
            QString start = current;
            for (qsizetype i = 0; i < words.size() && words[i].startsWith(u'-'); ++i) {
                if (words[i] == QLatin1StringView("-c")) {
                    ++i; // its value
                } else if (words[i] == QLatin1StringView("-C")) {
                    const QString path = resolvedPath(words.value(++i), start);
                    if (path.isEmpty())
                        return folders;
                    folders.append(path);
                    start = path; // git -C a -C b is a/b
                }
            }
        }
    }
    return folders;
}

QStringList toolPaths(const ToolCall &call, const QString &folder)
{
    QStringList paths;
    for (const QLatin1StringView field : {QLatin1StringView("file_path"), QLatin1StringView("path"),
                                          QLatin1StringView("notebook_path")}) {
        const QString path = resolvedPath(call.input[field].toString(), folder);
        if (!path.isEmpty())
            paths.append(path);
    }
    return paths + commandFolders(call.shellCommand(), folder);
}

QStringList touchedRepositories(const ToolCall &call, const QString &folder)
{
    QStringList repositories;
    if (!QDir::isAbsolutePath(folder))
        return repositories;
    const QString here = QDir::cleanPath(folder);
    for (const QString &path : QStringList{here} + toolPaths(call, here)) {
        // A text that the session read may name any server. Only to look there would wait for it,
        // and sign in to it on Windows. The server that the session works on is another matter.
        if (!serverOf(path).isEmpty() && serverOf(path) != serverOf(here))
            continue;
        const QString repository = repositoryOf(path);
        if (!repository.isEmpty() && !repositories.contains(repository, Qt::CaseInsensitive))
            repositories.append(repository);
    }
    return repositories;
}

} // namespace highraven
