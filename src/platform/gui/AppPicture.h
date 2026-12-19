#pragma once

#include "platform/core/AppPaths.h"

#include <QIcon>
#include <QImage>

namespace highraven
{

// How much of the square the tile fills. macOS leaves a tenth free on each side, so that all icons
// in the Dock have one size.
enum class IconGrid { Full, Mac };

// The app icons, drawn in code. All have the moon in a night sky, and before it the UI a raven on a
// summit, Reporter a raven's head and the collector a stack, as in the tray. Small ones have fewer
// and larger parts. The .ico and .icns files in resources/ are made from this by the target
// `highraven_icons`.
QImage appPicture(App app, int size, IconGrid grid = IconGrid::Full);

// For the windows. Not on macOS, where the Dock shows the bundle's.
QIcon appIcon(App app);

} // namespace highraven
