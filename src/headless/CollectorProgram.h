#pragma once

#include <QString>
#include <QStringList>

namespace highraven
{

class AppPaths;

// What comes after the common options, for the usage line.
QString collectorProgramUsage();

// highraven-collector with its commands (docs/collector.md, "Commands"). `arguments` starts with
// the command. Gives the exit code: 0 when it did its work, 1 when it could not, 2 when the command
// line is wrong. Needs a QCoreApplication.
int runCollectorProgram(const QString &program, const AppPaths &paths,
                        const QStringList &arguments);

} // namespace highraven
