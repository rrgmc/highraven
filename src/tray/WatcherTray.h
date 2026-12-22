#pragma once

#include "tray/Tray.h"

namespace highraven
{

class OwnCollector;
class Watcher;

// The app's icon (docs/one-app.md, "The icon and the settings"): Watcher's, and with `collector`
// that of this computer's collector too, which may be null. `watcher` runs, and both outlive it.
Tray::Program watcherTray(Watcher &watcher, const AppPaths &paths,
                          OwnCollector *collector = nullptr);

} // namespace highraven
