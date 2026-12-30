#include "ui/sessions/ComputersSettingsDialog.h"

namespace highraven
{

using namespace Qt::StringLiterals;

ComputersSettingsDialog::ComputersSettingsDialog(const CollectorData &collector,
                                                 const FilterSettings &settings, QWidget *parent,
                                                 const std::optional<PanelLook> &look,
                                                 const FilterAround &around)
    : PlainSettingsDialog(
          collector, settings.filter, settings.usesDashboardFilter, parent, look, around,
          tr("Click a machine to show only that one. Click it again to leave it out."),
          tr("Whether the dashboard's filter counts in this panel. Only its machines do here.")),
      m_settings(settings)
{
    setObjectName(u"computersSettingsDialog"_s);
    addHint();
    addFilter(tr("Machine"), &SessionFilter::machine);
    finish();
}

FilterSettings ComputersSettingsDialog::settings() const
{
    FilterSettings settings = m_settings;
    writeTo(settings.filter);
    settings.usesDashboardFilter = usesDashboardFilter();
    settings.filterFrom = filterFrom();
    return settings;
}

} // namespace highraven
