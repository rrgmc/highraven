#pragma once

#include "platform/core/AppPaths.h"

namespace highraven
{

// What the three GUI programs set the same on their QApplication: the name and the version, and
// that a QSettings() made without arguments keeps its file in the app's folder instead of the
// registry. Qt's own file dialog still remembers its folders in the registry, under QtProject: it
// asks for the system's format by name, which cannot be moved.
void setUpGuiApplication(const AppPaths &paths, App app);

} // namespace highraven
