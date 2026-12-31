#include "ui/dashboard/SessionDashboardRules.h"

#include "ui/dashboard/Dashboard.h"
#include "ui/dashboard/DashboardRules.h"
#include "ui/data/OldSettings.h"
#include "ui/data/PanelSettings.h"

#include <QJsonValue>
#include <QStringList>

#include <algorithm>
#include <utility>

namespace highraven
{

namespace
{

// Up to version 1.15 a session list could show the details at its right, inside of its panel
// (docs/design.md, "Settings of earlier versions"). A panel with the details stands there now,
// which goes by that list, unless one of the dashboard shows what is selected in it already.
void splitDetailsBeside(LayoutNode &tree)
{
    struct Beside {
        QString list;
        int share = 50; // of the width, in percent
    };
    QList<Beside> wanted;
    QStringList followed; // the lists that the panels with the details go by; "" is all of them
    layout::forEachPanel(tree, [&](Panel &panel) {
        if (panel.type == kSessionDetailsType)
            followed << panel.settings.value(kListKey).toString();
        if (panel.type != kSessionListType)
            return;
        const QJsonValue beside = panel.settings.take(QLatin1StringView("details_beside"));
        const QJsonValue share = panel.settings.take(QLatin1StringView("details_share"));
        if (beside.toBool())
            wanted.append({panel.id, std::clamp(share.toInt(50), 10, 90)});
    });
    for (const Beside &one : std::as_const(wanted)) {
        if (followed.contains(QString()) || followed.contains(one.list))
            continue;
        const std::vector<NodePath> cells = layout::cellPaths(tree);
        const auto cell = std::ranges::find_if(cells, [&](const NodePath &path) {
            const LayoutNode *node = layout::nodeAt(tree, path);
            return node->panel && node->panel->id == one.list;
        });
        if (cell == cells.end())
            continue;
        LayoutNode list = *layout::nodeAt(tree, *cell);
        LayoutNode details;
        details.panel = Panel{newId(), kSessionDetailsType, {}, {{kListKey, one.list}}};
        LayoutNode split;
        split.kind = LayoutNode::Kind::Split;
        split.dir = Qt::Horizontal;
        split.sizes = {double(100 - one.share), double(one.share)};
        split.children = {std::move(list), std::move(details)};
        LayoutNode *place = &tree;
        for (const int child : *cell)
            place = &place->children[child];
        *place = std::move(split);
    }
    if (!wanted.isEmpty())
        tree = layout::normalize(tree);
}

class SessionDashboardRules : public DashboardRules
{
public:
    void convert(Dashboard &dashboard) const override
    {
        dashboard.filter = withOneStatus(dashboard.filter);
        layout::forEachPanel(dashboard.layout, [](Panel &panel) {
            panel.settings = panelWithOneStatus(panel.settings);
        });
        splitDetailsBeside(dashboard.layout);
    }

    // Those that go by another panel go by its copy.
    void changeIds(Panel &panel, const QHash<QString, QString> &given) const override
    {
        const auto change = [&panel, &given](QLatin1StringView key) {
            const auto id = given.constFind(panel.settings.value(key).toString());
            if (id != given.cend())
                panel.settings.insert(key, *id);
        };
        change(kFilterFromKey);
        if (panel.type == kSessionDetailsType)
            change(kListKey);
    }
};

} // namespace

const DashboardRules &sessionDashboardRules()
{
    static const SessionDashboardRules rules;
    return rules;
}

} // namespace highraven
