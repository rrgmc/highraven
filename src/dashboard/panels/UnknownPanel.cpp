#include "dashboard/panels/UnknownPanel.h"

#include "dashboard/panels/MessagePanel.h"
#include "look/LineIcons.h"

#include <QCoreApplication>
#include <QGuiApplication>

namespace highraven
{

QString UnknownPanelType::name() const
{
    return QCoreApplication::translate("UnknownPanel", "Unknown panel");
}

QString UnknownPanelType::description() const
{
    return QCoreApplication::translate("UnknownPanel",
                                       "This version of %1 has no panel of the type "
                                       "\"%2\". Its settings are kept for a version that has.")
        .arg(QGuiApplication::applicationDisplayName(), m_id);
}

QIcon UnknownPanelType::icon() const
{
    return icons::icon(icons::LineIcon::Unknown);
}

PanelWidget *UnknownPanelType::createWidget(QWidget *parent) const
{
    return new MessagePanel(icon(), name(), description(), parent);
}

} // namespace highraven
