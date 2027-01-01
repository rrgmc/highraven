#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <QHash>
#include <QString>

namespace highraven
{

struct Dashboard;

// What only the app knows of the settings in a dashboard. Nothing reads or copies a dashboard
// without these: an old setting that nobody converts would go unnoticed. The app makes one, which
// outlives its DashboardStore.
class DashboardRules
{
public:
    DashboardRules() = default;
    virtual ~DashboardRules() = default;
    Q_DISABLE_COPY_MOVE(DashboardRules)

    // Brings a dashboard that was read, with what an earlier version put in its filter and its
    // panels, to the form of this version. Every panel has an ID of its own by then.
    virtual void convert(Dashboard &dashboard) const = 0;
    // For each panel of a copy: gives the settings that hold the ID of another panel its new one.
    // `given` has the new IDs by the old ones. An ID that is not in it stays.
    virtual void changeIds(Panel &panel, const QHash<QString, QString> &given) const = 0;
};

} // namespace highraven
