#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// The commands of highraven-collector that are about this computer's agents, and the collectors
// that it sends to (docs/watcher.md, "Commands"). They say what they did on stdout, and what went
// wrong on stderr.
bool isWatcherCommand(const QString &command);

// Runs one and gives the exit code: 0 when it did its work, 1 when it could not, 2 when the command
// line is wrong. `arguments` starts with the command. Needs a QCoreApplication.
int runWatcherCommand(const QString &program, const AppPaths &paths, const QStringList &arguments);

} // namespace highraven
