#pragma once

#include "tray/Tray.h"

namespace highraven
{

class OwnCollector;
class Reporter;

// The app's icon (docs/one-app.md, "The icon and the settings"): Reporter's, and with `collector`
// that of this computer's collector too, which may be null. `reporter` runs, and both outlive it.
Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths,
                           OwnCollector *collector = nullptr);

} // namespace highraven
