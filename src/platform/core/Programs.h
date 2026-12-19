#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

namespace highraven
{

// One of our other programs, such as "highraven-hook": they are all installed beside each other.
// On macOS those with a window or an icon are in a bundle of their own, and this is the program
// inside it. Needs a QCoreApplication. The file may not be there.
QString programFile(const QString &name);

// The version of Reporter or of the collector with an icon.
QString trayProgram(App app);

} // namespace highraven
