#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// The commands of highraven-reporter, all but `run` (docs/watcher.md, "Commands"). They say what
// they did on stdout, and what went wrong on stderr.

// "run|start|stop|…", for the usage line.
extern const char kWatcherUsage[];

// Runs one and gives the exit code: 0 when it did its work, 1 when it could not, 2 when the command
// line is wrong. `arguments` starts with the command. Needs a QCoreApplication.
int runWatcherCommand(const QString &program, const AppPaths &paths, const QStringList &arguments);

} // namespace highraven
