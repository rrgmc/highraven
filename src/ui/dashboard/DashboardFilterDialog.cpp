#include "ui/dashboard/DashboardFilterDialog.h"

#include "mirante/dashboard/DashboardStore.h"
#include "ui/data/PanelSettings.h"

namespace highraven
{

using namespace Qt::StringLiterals;

DashboardFilterDialog::DashboardFilterDialog(const CollectorData &collector,
                                             const SessionFilter &filter, QWidget *parent)
    : FilterDialog(collector, filter,
                   tr("Every panel of this dashboard shows only these sessions, on top of its own "
                      "filter. A panel can do without it: see its filter."),
                   parent)
{
    setObjectName(u"dashboardFilterDialog"_s);
    setWindowTitle(tr("Dashboard filter"));
}

void DashboardFilterDialog::edit(mirante::DashboardStore &store, const QString &dashboard,
                                 const CollectorData &collector, QWidget *parent)
{
    const mirante::Dashboard *found = store.find(dashboard);
    if (!found)
        return;
    const QJsonObject stored = found->filter; // the dashboard can go meanwhile
    DashboardFilterDialog dialog(collector, SessionFilter::fromJson(stored), parent);
    if (dialog.exec() == QDialog::Accepted)
        store.setFilter(dashboard, filterToJson(dialog.filter(), stored));
}

} // namespace highraven
