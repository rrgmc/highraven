#pragma once

#include "platform/core/AppPaths.h"

#include <QString>

namespace highraven
{

// One of our other programs, such as "highraven-hook": they are all installed beside each other.
// On macOS that is three apps in one folder, with the hook and the commands inside the app that
// they belong to. Needs a QCoreApplication. The file may not be there.
QString programFile(const QString &name);

// The one app: Reporter with its icon, which also starts the collector.
QString trayProgram();

} // namespace highraven
