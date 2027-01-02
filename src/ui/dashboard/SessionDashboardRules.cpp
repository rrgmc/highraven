#include "ui/dashboard/SessionDashboardRules.h"

#include "mirante/dashboard/Dashboard.h"
#include "mirante/dashboard/DashboardRules.h"
#include "ui/data/PanelSettings.h"

namespace highraven
{

namespace
{

class SessionDashboardRules : public mirante::DashboardRules
{
public:
    // Nothing to convert at present (docs/design.md, "Settings of earlier versions"). A change that
    // an earlier version's dashboards do not fit converts them here (AGENTS.md).
    void convert(mirante::Dashboard &) const override {}

    // Those that go by another panel go by its copy.
    void changeIds(mirante::Panel &panel, const QHash<QString, QString> &given) const override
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

const mirante::DashboardRules &sessionDashboardRules()
{
    static const SessionDashboardRules rules;
    return rules;
}

} // namespace highraven
