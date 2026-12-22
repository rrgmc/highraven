#include "ui/panels/NotificationsPanel.h"

namespace highraven
{

NotificationsPanel::NotificationsPanel(const PanelServices &services, QWidget *parent)
    : ActivityPanel(services, ActivityModel::Shows::Notices, parent)
{
}

DataPanel::Message NotificationsPanel::emptyMessage() const
{
    if (wholeFilter().isEmpty())
        return {tr("No notifications yet"), {}, false};
    return ActivityPanel::emptyMessage();
}

} // namespace highraven
