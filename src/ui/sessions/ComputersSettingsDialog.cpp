#include "ui/sessions/ComputersSettingsDialog.h"

namespace highraven
{

using namespace Qt::StringLiterals;

ComputersSettingsDialog::ComputersSettingsDialog(const CollectorData &collector,
                                                 const FilterSettings &settings, QWidget *parent,
                                                 const std::optional<PanelLook> &look)
    : PlainSettingsDialog(collector, settings.filter, parent, look), m_settings(settings)
{
    setObjectName(u"computersSettingsDialog"_s);
    addDashboardSwitch(settings.usesDashboardFilter,
                       tr("Only the machines of that filter count here."));
    addHint(tr("Click a machine to show only that one. Click it again to leave it out."));
    addFilter(tr("Machine"), &SessionFilter::machine);
    finish();
}

FilterSettings ComputersSettingsDialog::settings() const
{
    FilterSettings settings = m_settings;
    writeTo(settings.filter);
    settings.usesDashboardFilter = usesDashboardFilter();
    return settings;
}

} // namespace highraven
