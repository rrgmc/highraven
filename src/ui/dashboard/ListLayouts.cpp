#include "ui/dashboard/ListLayouts.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/data/PanelSettings.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QSet>

#include <vector>

namespace highraven::listlayouts
{

namespace
{

QString layoutOf(const Panel &panel)
{
    return panel.type == kSessionListType ? panel.settings.value(kLayoutKey).toString() : QString();
}

} // namespace

Dashboard toExport(Dashboard dashboard, const SessionLayoutSet &layouts)
{
    QJsonArray used;
    QSet<QString> seen;
    layout::forEachPanel(dashboard.layout, [&](Panel &panel) {
        if (panel.type != kSessionListType)
            return;
        const SessionLayout &layout = layouts.used(layoutOf(panel));
        panel.settings.insert(kLayoutKey, layout.id);
        if (seen.contains(layout.id))
            return;
        seen.insert(layout.id);
        used.append(SessionLayoutSet::toExport(layout));
    });
    dashboard.extra.insert(kExportKey, used);
    return dashboard;
}

void adopt(Dashboard &dashboard, SessionLayoutSet &layouts, const SessionLook &inSettings)
{
    if (const QJsonValue given = dashboard.extra.take(kExportKey); given.isArray()) {
        QHash<QString, QString> here; // by the ID that they came with
        const QJsonArray all = given.toArray();
        for (const auto &one : all) {
            const QString id = one.toObject().value(QLatin1StringView("id")).toString();
            if (!here.contains(id))
                here.insert(id, layouts.take(one.toObject()));
        }
        layout::forEachPanel(dashboard.layout, [&here](Panel &panel) {
            if (const QString id = here.value(layoutOf(panel)); !id.isEmpty())
                panel.settings.insert(kLayoutKey, id);
        });
        return;
    }
    layout::forEachPanel(dashboard.layout, [&](Panel &panel) {
        if (panel.type != kSessionListType || layouts.find(layoutOf(panel)))
            return;
        const QString name = panel.title.isEmpty() ? dashboard.name : panel.title;
        panel.settings.insert(kLayoutKey,
                              layouts.withLook(lookOfSwitches(panel.settings, inSettings), name));
    });
}

void convert(DashboardStore &store, SessionLayouts &layouts, const SessionLook &inSettings)
{
    SessionLayoutSet set = layouts.set();
    std::vector<Dashboard> all = store.dashboards();
    for (Dashboard &dashboard : all)
        adopt(dashboard, set, inSettings);
    set.setDefault(
        set.withLook(inSettings, QCoreApplication::translate("ListLayouts", "From Settings")));
    // The layouts first, so that no list ever names one that was not written. When a file cannot be
    // written, the next start tries again.
    if (!layouts.change(set))
        return;
    for (const Dashboard &dashboard : all) {
        layout::forEachPanel(dashboard.layout, [&](const Panel &panel) {
            if (panel.type == kSessionListType)
                store.setPanel(dashboard.id, panel);
        });
    }
    if (store.flush())
        layouts.setConverted();
}

QStringList chosenIn(const DashboardStore &store)
{
    QStringList chosen;
    for (const Dashboard &dashboard : store.dashboards()) {
        layout::forEachPanel(dashboard.layout, [&chosen](const Panel &panel) {
            if (panel.type == kSessionListType)
                chosen << layoutOf(panel);
        });
    }
    return chosen;
}

} // namespace highraven::listlayouts
