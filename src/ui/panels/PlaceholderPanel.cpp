#include "ui/panels/PlaceholderPanel.h"

#include "ui/panels/MessagePanel.h"
#include "ui/style/Icons.h"

#include <QCoreApplication>

namespace highraven
{

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("PlaceholderPanel", text);
}

} // namespace

PlaceholderPanelType::PlaceholderPanelType(const QString &id, const QString &name,
                                           const QString &description, const QIcon &icon)
    : m_id(id), m_name(name), m_description(description), m_icon(icon)
{
}

PanelWidget *PlaceholderPanelType::createWidget(QWidget *parent) const
{
    return new MessagePanel(m_icon, m_name, tr("This panel is not built yet."), parent);
}

void addPlaceholderPanels(PanelRegistry &registry)
{
    registry.add(std::make_unique<PlaceholderPanelType>(
        QStringLiteral("sessions"), tr("Sessions"), tr("The sessions of every computer, in groups"),
        icons::icon(icons::Icon::Sessions)));
    registry.add(std::make_unique<PlaceholderPanelType>(QStringLiteral("activity"), tr("Activity"),
                                                        tr("What happened, the newest first"),
                                                        icons::icon(icons::Icon::Activity)));
    registry.add(std::make_unique<PlaceholderPanelType>(
        QStringLiteral("hours"), tr("Hours"),
        tr("Each hour, with the working time of its sessions"), icons::icon(icons::Icon::Hours)));
}

} // namespace highraven
