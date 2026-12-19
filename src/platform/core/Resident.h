#pragma once

#include "platform/core/InstanceLock.h"

#include <QString>

namespace highraven
{

// The life of Reporter and of the collector, the same in their tray and headless programs.
// `started` is what their start() gave. When it took the lock, this runs the application's event
// loop until something quits it or the system asks the program to stop, and gives the exit code.
// When another copy runs already, it says so and gives 0: launchd starts a program that failed
// again and again (docs/platforms.md, "Starting at logon").
int runResident(const QString &program, const AppPaths &paths, InstanceLock::Result started,
                const QString &error);

} // namespace highraven
