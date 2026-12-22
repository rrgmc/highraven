#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace highraven
{

// The command line, without needing a QCoreApplication: --version must work with no display.
QStringList programArguments(int argc, char *argv[]);

// Write a line to stdout or stderr. They work in the programs without a console on Windows too,
// when started from a terminal or with a pipe; with neither, the line is lost.
void printLine(const QString &line);
void printErrorLine(const QString &line);

// How wide the terminal is that stdout goes to, when it shows colours set with ANSI codes. Nothing
// for a pipe, a file, and a terminal without them.
std::optional<int> terminalColumns();
// Writes lines with such codes in them. Only for a terminal that has them.
void printTerminalLines(const QStringList &lines);

} // namespace highraven
