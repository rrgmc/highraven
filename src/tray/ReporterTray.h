#pragma once

#include "tray/Tray.h"

namespace highraven
{

class Reporter;

// Reporter's icon. `reporter` runs, and outlives it.
Tray::Program reporterTray(Reporter &reporter, const AppPaths &paths);

} // namespace highraven
