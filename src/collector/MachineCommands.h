#pragma once

#include "platform/core/AppPaths.h"

namespace highraven
{

// The commands of highraven-collector for its paired machines, for a computer without a display.
// They speak to the running collector, print to stdout, and give the exit code: 0 when done, 1 when
// not. Each needs a QCoreApplication.

// "pair": opens pairing, shows the number, and asks whether it is the same on the machine.
int pairAMachine(const AppPaths &paths);
// "machines"
int printMachines(const AppPaths &paths);
// "machines remove <number or name>"
int removeMachine(const AppPaths &paths, const QString &which);

} // namespace highraven
