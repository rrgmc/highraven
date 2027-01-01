#include "ui/panels/DataPanelTypes.h"

#include "mirante/dashboard/panels/PanelRegistry.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/ActivityPanel.h"
#include "ui/panels/ComputersPanel.h"
#include "ui/panels/HoursPanel.h"
#include "ui/panels/NotificationsPanel.h"
#include "ui/panels/SessionCountsPanel.h"
#include "ui/panels/SessionDetailsPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/panels/UsagePanel.h"
#include "ui/style/Icons.h"

#include <QCoreApplication>

#include <memory>
#include <optional>

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("DataPanelTypes", text);
}

// Hues far enough apart that these types are told apart.
constexpr int kBlue = 215;
constexpr int kViolet = 270;
constexpr int kAmber = 35;
constexpr int kTeal = 185;

// They differ in what they say of themselves and in their widget.
template <typename Widget>
class DataPanelType : public mirante::PanelType
{
public:
    DataPanelType(const PanelServices &services, const QString &id, const QString &name,
                  const QString &description, icons::Icon icon, std::optional<int> hue = {},
                  const QJsonObject &settings = {})
        : m_services(services),
          m_id(id),
          m_name(name),
          m_description(description),
          m_icon(icon),
          m_hue(hue),
          m_settings(settings)
    {
    }

    QString id() const override { return m_id; }
    QString name() const override { return m_name; }
    QString description() const override { return m_description; }
    QIcon icon() const override { return icons::icon(m_icon); }
    int hue() const override { return m_hue ? *m_hue : mirante::PanelType::hue(); }
    QJsonObject defaultSettings() const override { return m_settings; }
    mirante::PanelWidget *createWidget(QWidget *parent) const override
    {
        return new Widget(m_services, parent);
    }

private:
    PanelServices m_services;
    QString m_id;
    QString m_name;
    QString m_description;
    icons::Icon m_icon;
    std::optional<int> m_hue; // of its own
    QJsonObject m_settings;   // of a new one
};

} // namespace

void addDataPanels(mirante::PanelRegistry &registry, const PanelServices &services)
{
    registry.add(std::make_unique<DataPanelType<SessionListPanel>>(
        services, u"sessions"_s, tr("Sessions"), tr("The sessions of every computer, in groups"),
        icons::Icon::Sessions, kBlue, SessionListSettings::ofNewList().toJson()));
    registry.add(std::make_unique<DataPanelType<SessionCountsPanel>>(
        services, u"counts"_s, tr("Session counts"),
        tr("How many sessions each group has, as colored boxes"), icons::Icon::SessionCounts));
    registry.add(std::make_unique<DataPanelType<SessionDetailsPanel>>(
        services, kSessionDetailsType, tr("Session details"),
        tr("The details of the session that is selected in the session lists"),
        icons::Icon::SessionDetails));
    registry.add(std::make_unique<DataPanelType<ActivityPanel>>(
        services, u"activity"_s, tr("Activity"), tr("What happened, the newest first"),
        icons::Icon::Activity, kViolet));
    registry.add(std::make_unique<DataPanelType<NotificationsPanel>>(
        services, u"notifications"_s, tr("Notifications"),
        tr("The last notifications, with what each session asked"), icons::Icon::Notifications,
        kAmber));
    registry.add(std::make_unique<DataPanelType<HoursPanel>>(
        services, u"hours"_s, tr("Hours"), tr("Each hour, with the working time of its sessions"),
        icons::Icon::Hours, kTeal));
    registry.add(std::make_unique<DataPanelType<UsagePanel>>(
        services, u"usage"_s, tr("Account usage"),
        tr("How much of each account's plan is used, and when it starts again"),
        icons::Icon::Usage));
    registry.add(std::make_unique<DataPanelType<ComputersPanel>>(
        services, u"computers"_s, tr("Computers"),
        tr("How much of the processor and the memory of each computer is used"),
        icons::Icon::Machine));
}

} // namespace highraven
