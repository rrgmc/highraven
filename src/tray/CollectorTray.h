#pragma once

#include "tray/Tray.h"

namespace highraven
{

class Collector;

// The collector's icon. `collector` runs, and outlives it.
Tray::Program collectorTray(Collector &collector, const AppPaths &paths);

} // namespace highraven
