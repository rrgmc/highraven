#pragma once

#include "ui/dashboard/Dashboard.h"
#include "ui/data/SessionLayouts.h"

#include <QStringList>

namespace highraven
{

class DashboardStore;

// The session layouts that the lists of dashboards refer to: in an exported dashboard, and for the
// dashboards of a version that had none.
namespace listlayouts
{

// In an exported dashboard, beside its panels: the layouts that its lists use.
inline constexpr QLatin1StringView kExportKey{"layouts"};

// The dashboard with those layouts. Its lists that follow the default name it, so that they look
// the same where another one is the default.
Dashboard toExport(Dashboard dashboard, const SessionLayoutSet &layouts);

// Makes the lists of a dashboard from elsewhere refer to layouts of `layouts`. Those that came with
// it are added where they are missing. A dashboard without any is of an older version: each of its
// lists gets the layout that looks as its switches say, and where they say nothing, as
// `inSettings`. That is a copy: it can be the look of a layout in `layouts`, which moves in memory
// when one is added.
void adopt(Dashboard &dashboard, SessionLayoutSet &layouts, SessionLook inSettings);

// The same for all the dashboards of this computer, once: at the first start of a version with
// layouts. `inSettings` is what File > Settings had for every list, which becomes the default
// layout.
void convert(DashboardStore &store, SessionLayouts &layouts, const SessionLook &inSettings);

// What each session list of these dashboards has chosen, for SessionLayouts::setLists(): of every
// dashboard, also a closed one or one in a window of its own.
QStringList chosenIn(const DashboardStore &store);

} // namespace listlayouts

} // namespace highraven
