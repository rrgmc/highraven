#include "ui/dashboard/ListLayouts.h"

#include "ui/dashboard/DashboardStore.h"
#include "ui/data/PanelSettings.h"

#include <QHash>
#include <QJsonArray>
#include <QSet>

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
        if (panel.type == kSessionDetailsType)
            panel.settings.remove(kPinnedKey);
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

void adopt(Dashboard &dashboard, SessionLayoutSet &layouts)
{
    QHash<QString, QString> here; // by the ID that they came with
    const QJsonArray all = dashboard.extra.take(kExportKey).toArray();
    for (const auto &one : all) {
        const QString id = one.toObject().value(QLatin1StringView("id")).toString();
        if (!here.contains(id))
            here.insert(id, layouts.take(one.toObject()));
    }
    layout::forEachPanel(dashboard.layout, [&here](Panel &panel) {
        if (const QString id = here.value(layoutOf(panel)); !id.isEmpty())
            panel.settings.insert(kLayoutKey, id);
    });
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
