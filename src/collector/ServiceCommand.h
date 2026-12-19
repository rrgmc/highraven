#pragma once

#include "platform/core/AppPaths.h"

#include <QString>
#include <QStringList>

namespace highraven
{

// "service install", "uninstall", "start", "stop" and "status", which are about the Windows service
// of the collector; "pair" and "machines", which ask the collector in it; and "run", which only
// Windows gives (docs/collector.md, "The Windows service"). On other systems it says what to use
// there.
//
// `arguments` starts with "service", and `paths` are those of --data: the service of the installed
// copy has a folder of its own, outside of any home folder. Gives the exit code. Needs a
// QCoreApplication and useSystemTls().
int runServiceCommand(const QString &program, const AppPaths &paths, const QStringList &arguments);

// Whether the collector of this computer runs as a Windows service, which has the ports that
// another collector would want. Always false on other systems, and for a test copy, which has ports
// of its own.
bool isServiceRunning(const AppPaths &paths);

} // namespace highraven
