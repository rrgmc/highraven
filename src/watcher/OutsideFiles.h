#pragma once

#include <QIODevice>
#include <QString>
#include <QStringList>

class QFile;

namespace highraven
{

// Files whose path comes from outside: from a hook, or from a repository that may be a stranger's.
// Every path is given as Qt writes it, with forward slashes, or as Windows does.

// The server that `path` is on, in small letters: of //server/share, and of a drive that is
// connected to one. Empty on this computer. Asks no server.
QString serverOf(const QString &path);

// Whether to stay away from `path`. Only to look at another server signs in to it on Windows, which
// gives it something to guess the password from, so nobody else may choose one. Those that the
// `places` are on, such as the session's folder, are used anyway. A device, such as a pipe, is
// never a file.
bool isElsewhere(const QString &path, const QStringList &places);

// Opens `file` to read it, when it is a file: a pipe or a device could be read without end.
bool openFile(QFile &file, QIODevice::OpenMode how = QIODevice::ReadOnly);

// The server of a drive that is connected to one. One file for each system.
QString serverOfDrive(const QString &path);

} // namespace highraven
