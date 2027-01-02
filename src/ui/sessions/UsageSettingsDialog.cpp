#include "ui/sessions/UsageSettingsDialog.h"

#include "mirante/look/Card.h"

#include <QCheckBox>
#include <QComboBox>

namespace highraven
{

using namespace Qt::StringLiterals;

UsageSettingsDialog::UsageSettingsDialog(const CollectorData &collector,
                                         const UsageSettings &settings, QWidget *parent,
                                         const std::optional<mirante::PanelLook> &look,
                                         const FilterAround &around)
    : PlainSettingsDialog(
          collector, settings.filter, settings.usesDashboardFilter, parent, look, around,
          tr("Click a value to show only its accounts. Click it again to leave them out."),
          tr("Whether the dashboard's filter counts in this panel. Only its accounts and its "
             "agents do here.")),
      m_settings(settings)
{
    setObjectName(u"usageSettingsDialog"_s);
    m_order = new QComboBox(form());
    m_order->setObjectName(u"order"_s);
    m_order->setAttribute(Qt::WA_LayoutUsesWidgetRect);
    m_order->addItem(tr("Fullest limit first"), int(UsageOrder::Fullest));
    m_order->addItem(tr("Name"), int(UsageOrder::Name));
    m_order->setCurrentIndex(m_order->findData(int(settings.order)));
    m_order->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    form()->addRow(tr("Sort by"), m_order);
    m_modelLimits =
        addSwitch(tr("Show the limits of single models"), u"modelLimits"_s, settings.modelLimits);
    m_modelLimits->setToolTip(tr("An account that has only such limits shows them either way."));
    addHint();
    addFilter(tr("Account"), &SessionFilter::account);
    addFilter(tr("Agent"), &SessionFilter::agent);
    finish();
}

UsageSettings UsageSettingsDialog::settings() const
{
    UsageSettings settings = m_settings;
    writeTo(settings.filter);
    settings.order = UsageOrder(m_order->currentData().toInt());
    settings.modelLimits = m_modelLimits->isChecked();
    settings.usesDashboardFilter = usesDashboardFilter();
    settings.filterFrom = filterFrom();
    return settings;
}

} // namespace highraven
