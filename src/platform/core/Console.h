#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

// The command line, without needing a QCoreApplication: --version must work with no display.
QStringList programArguments(int argc, char *argv[]);

// Write a line to stdout or stderr. They work in the programs without a console on Windows too,
// when started from a terminal or with a pipe; with neither, the line is lost.
void printLine(const QString &line);
void printErrorLine(const QString &line);

} // namespace highraven
