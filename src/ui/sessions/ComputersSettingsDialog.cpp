#include "ui/sessions/ComputersSettingsDialog.h"

#include "dialogs/Card.h"

#include <QComboBox>

namespace highraven
{

using namespace Qt::StringLiterals;

ComputersSettingsDialog::ComputersSettingsDialog(const CollectorData &collector,
                                                 const ComputersSettings &settings, QWidget *parent,
                                                 const std::optional<PanelLook> &look,
                                                 const FilterAround &around)
    : PlainSettingsDialog(
          collector, settings.filter, settings.usesDashboardFilter, parent, look, around,
          tr("Click a machine to show only that one. Click it again to leave it out."),
          tr("Whether the dashboard's filter counts in this panel. Only its machines do here.")),
      m_settings(settings)
{
    setObjectName(u"computersSettingsDialog"_s);
    m_view = new QComboBox(form());
    m_view->setObjectName(u"view"_s);
    m_view->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    for (const ComputersView view : kComputersViews)
        m_view->addItem(nameOf(view), int(view));
    m_view->setCurrentIndex(m_view->findData(int(settings.view)));
    m_view->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_view->setToolTip(
        tr("A chart of the last hour, two lines or one line high, or a bar with only "
           "the newest reading."));
    form()->addRow(tr("Show as"), m_view);
    addHint();
    addFilter(tr("Machine"), &SessionFilter::machine);
    finish();
}

ComputersSettings ComputersSettingsDialog::settings() const
{
    ComputersSettings settings = m_settings;
    writeTo(settings.filter);
    settings.view = ComputersView(m_view->currentData().toInt());
    settings.usesDashboardFilter = usesDashboardFilter();
    settings.filterFrom = filterFrom();
    return settings;
}

} // namespace highraven
