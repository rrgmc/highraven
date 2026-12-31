#include "ui/dashboard/SessionDashboardRules.h"

#include "ui/dashboard/Dashboard.h"
#include "ui/dashboard/DashboardRules.h"
#include "ui/data/PanelSettings.h"

namespace highraven
{

namespace
{

class SessionDashboardRules : public DashboardRules
{
public:
    // Nothing to convert at present (docs/design.md, "Settings of earlier versions"). A change that
    // an earlier version's dashboards do not fit converts them here (AGENTS.md).
    void convert(Dashboard &) const override {}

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
