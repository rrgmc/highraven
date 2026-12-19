#include "ui/panels/UnknownPanel.h"

#include "ui/panels/MessagePanel.h"
#include "ui/style/Icons.h"

#include <QCoreApplication>

namespace highraven
{

QString UnknownPanelType::name() const
{
    return QCoreApplication::translate("UnknownPanel", "Unknown panel");
}

QString UnknownPanelType::description() const
{
    return QCoreApplication::translate("UnknownPanel",
                                       "This version of High Raven has no panel of the type "
                                       "\"%1\". Its settings are kept for a version that has.")
        .arg(m_id);
}

QIcon UnknownPanelType::icon() const
{
    return icons::icon(icons::Icon::Unknown);
}

PanelWidget *UnknownPanelType::createWidget(QWidget *parent) const
{
    return new MessagePanel(icon(), name(), description(), parent);
}

} // namespace highraven
