#pragma once

#include <QString>

class QWidget;

namespace mirante
{
class DashboardStore;
} // namespace mirante

namespace highraven
{

class SessionLayouts;

// A dashboard as a file to keep or to give away: only the dashboard and the layouts that its
// session lists use, with nothing of where its window was. Without layouts, as in a window with no
// collector, those are left as they are.
namespace dashboardfiles
{

bool write(const mirante::DashboardStore &store, const SessionLayouts *layouts,
           const QString &dashboard, const QString &file, QString *error);
// Adds the dashboard in the file, with new IDs, and gives its ID. Empty when it cannot be read.
QString read(mirante::DashboardStore &store, SessionLayouts *layouts, const QString &file,
             QString *error);

// The same with a file dialog, and a message when it fails.
void exportTo(const mirante::DashboardStore &store, const SessionLayouts *layouts,
              const QString &dashboard, QWidget *parent);
QString importFrom(mirante::DashboardStore &store, SessionLayouts *layouts, QWidget *parent);

} // namespace dashboardfiles

} // namespace highraven
