#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

namespace highraven
{

// Whether the app runs for this data folder, with or without an icon: its lock says so, whatever it
// is doing.
bool isProgramRunning(const AppPaths &paths, App app);

// Asks Reporter or the collector that runs to stop, and waits until it has. True as well when none
// runs. On failure gives false and says why in `error`.
bool stopProgram(const AppPaths &paths, App app, QString *error);

// The same for the UI, which saves its windows first.
bool stopUi(const AppPaths &paths, QString *error);

} // namespace highraven
