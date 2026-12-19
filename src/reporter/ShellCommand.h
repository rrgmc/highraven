#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace highraven
{

// The simple commands of a shell command line, each as its words: cut at &&, ||, ;, |, & and line
// breaks, and the words at spaces and tabs. Quotes hold a word together; a backslash stays, being a
// separator of paths on Windows. Enough to see what is run, for Bash and PowerShell, and no more.
QList<QStringList> splitCommand(const QString &command);

// The name that a command's word gives, in small letters: "(GIT.exe" gives "git".
QString commandName(const QString &word);

} // namespace highraven
