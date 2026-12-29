#pragma once

#include "ui/dashboard/Dashboard.h"
#include "ui/data/SessionLayouts.h"

#include <QStringList>

namespace highraven
{

class DashboardStore;

// The session layouts that the lists of dashboards refer to, in an exported dashboard.
namespace listlayouts
{

// In an exported dashboard, beside its panels: the layouts that its lists use.
inline constexpr QLatin1StringView kExportKey{"layouts"};

// The dashboard with those layouts. Its lists that follow the default name it, so that they look
// the same where another one is the default.
// Without the sessions that its panels are pinned to.
Dashboard toExport(Dashboard dashboard, const SessionLayoutSet &layouts);

// Makes the lists of a dashboard from elsewhere refer to layouts of `layouts`. Those that came with
// it are added where they are missing.
void adopt(Dashboard &dashboard, SessionLayoutSet &layouts);

// What each session list of these dashboards has chosen, for SessionLayouts::setLists(): of every
// dashboard, also a closed one or one in a window of its own.
QStringList chosenIn(const DashboardStore &store);

} // namespace listlayouts

} // namespace highraven
