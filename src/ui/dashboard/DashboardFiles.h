#pragma once

#include <QString>

class QWidget;

namespace highraven
{

class DashboardStore;

// A dashboard as a file to keep or to give away: only the dashboard, with nothing of where its
// window was.
namespace dashboardfiles
{

bool write(const DashboardStore &store, const QString &dashboard, const QString &file,
           QString *error);
// Adds the dashboard in the file, with new IDs, and gives its ID. Empty when it cannot be read.
QString read(DashboardStore &store, const QString &file, QString *error);

// The same with a file dialog, and a message when it fails.
void exportTo(const DashboardStore &store, const QString &dashboard, QWidget *parent);
QString importFrom(DashboardStore &store, QWidget *parent);

} // namespace dashboardfiles

} // namespace highraven
