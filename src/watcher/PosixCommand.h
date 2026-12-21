#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

// `words` as a command for /bin/sh, and the other way. Nothing for a command that is not written
// so. For macOS and Linux only.
QString posixCommand(const QStringList &words);
QStringList posixWords(const QString &command);

} // namespace highraven
