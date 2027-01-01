#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <QJsonObject>
#include <QString>

#include <optional>

namespace highraven
{

class DashboardRules;

// One dashboard, as its file holds it (docs/design.md, "Storage"). Whether its tab is open, and
// where its window is, are not part of it: an app that wants to keep them does so itself.
struct Dashboard {
    QString id;
    QString name;
    QString color; // "#4a7bd0", or empty
    int order = 0; // of the tabs and of the list
    // What narrows every panel on it that does not say otherwise, in the format of a panel's
    // filter. Only the panels know what is in it.
    QJsonObject filter;
    LayoutNode layout;

    // Keys this version does not know, written back unchanged.
    QJsonObject extra;
};

// A new ID for a dashboard or a panel. Safe as the name of a file.
QString newId();

QJsonObject dashboardToJson(const Dashboard &dashboard);

// Gives nothing, and says why in `error`, when it is not a dashboard, or when a newer version made
// it in a way that this one could damage. Panels with no ID, or with that of another panel, get new
// ones. The rules convert what an earlier version wrote.
std::optional<Dashboard> dashboardFromJson(const QByteArray &json, const DashboardRules &rules,
                                           QString *error = nullptr);

// The same dashboard with new IDs for it and for every panel, as importing makes it.
Dashboard withNewIds(Dashboard dashboard, const DashboardRules &rules);

} // namespace highraven
