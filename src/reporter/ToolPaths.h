#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

struct ToolCall;

// Which folders and files a tool's call works on. Every path given here is absolute and clean, with
// forward slashes. Nothing here asks the file system, except touchedRepositories().

// `path` as the system writes it. On Windows, where a tool can run in Git Bash, /x/folder is a
// drive and a path that starts with one slash is on the drive of `base`. One file for each system.
QString nativePath(const QString &path, const QString &base);

// `path`, as a tool wrote it, made absolute from the folder `base`, with ~ as the home folder.
// Empty when that takes a shell: it holds a variable or a wildcard, or it is a URL.
QString resolvedPath(const QString &path, const QString &base);

// The folders that a shell command goes to with cd, or points git at with -C, in order. Each cd
// moves the folder that the later paths start from. Ends at the first one that is not known.
QStringList commandFolders(const QString &command, const QString &folder);

// The paths in a call's input, and the folders of its command.
QStringList toolPaths(const ToolCall &call, const QString &folder);

// The repositories that a call made in `folder` touches, as repositoryOf() gives them, each once:
// the one that holds the folder first.
QStringList touchedRepositories(const ToolCall &call, const QString &folder);

} // namespace highraven
