#include "ui/panels/UsagePanel.h"

#include "ui/data/UsageModel.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/UsageDelegate.h"
#include "ui/sessions/UsageSettingsDialog.h"

#include <QLayout>

namespace highraven
{

using namespace Qt::StringLiterals;

UsagePanel::UsagePanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_model(new UsageModel(services.data, this))
{
    m_view = new RowListView(m_model, new UsageDelegate(*m_model, this), this);
    m_view->setObjectName(u"usageList"_s);
    m_view->setAccessibleName(tr("Account usage"));
    setList(m_view);
    setFocusProxy(m_view);
    connect(m_model, &UsageModel::changed, this, [this] {
        m_view->viewport()->update(); // the ages
        updateState();
        emit changed();
    });
}

int UsagePanel::heightForAll() const
{
    if (isEmpty())
        return 0;
    int lines = 0;
    for (int row = 0; row < m_model->rowCount(); ++row)
        lines += m_view->sizeHintForIndex(m_model->index(row)).height();
    // With what is over the list, such as that the collector does not answer.
    layout()->activate();
    return height() - m_view->parentWidget()->height() + lines;
}

void UsagePanel::setSettings(const QJsonObject &settings)
{
    m_settings = UsageSettings::fromJson(settings);
    m_model->setOrder(m_settings.order);
    m_model->setModelLimits(m_settings.modelLimits);
    applyFilter();
    updateState();
}

void UsagePanel::setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick)
{
    const auto own = [](const QJsonObject &filter) {
        return UsageSettings::ofAccounts(SessionFilter::fromJson(filter)).toJson();
    };
    DataPanel::setOuterFilters(own(dashboard), own(quick));
}

void UsagePanel::edit()
{
    UsageSettingsDialog dialog(collector(), m_settings, window(), look());
    if (dialog.exec() != QDialog::Accepted)
        return;
    setSettings(dialog.settings().toJson());
    emit settingsChanged();
    if (dialog.look())
        changeLook(*dialog.look());
}

void UsagePanel::applyFilter()
{
    m_model->setFilter(wholeFilter());
}

void UsagePanel::setActive(bool active)
{
    m_model->setActive(active);
}

bool UsagePanel::isEmpty() const
{
    return m_model->rowCount() == 0;
}

bool UsagePanel::isLoaded() const
{
    return collector().usageState() != CollectorData::UsageState::Loading;
}

DataPanel::Message UsagePanel::emptyMessage() const
{
    switch (collector().usageState()) {
    case CollectorData::UsageState::TooOld:
        return {tr("%1 is too old for this").arg(collector().collectorName()),
                tr("It does not keep how much of each account's plan is used. Update it to see "
                   "that here."),
                false};
    case CollectorData::UsageState::Failed:
        return {tr("The usage of the accounts cannot be loaded"), {}, false};
    case CollectorData::UsageState::Loading:
    case CollectorData::UsageState::Loaded:
        break;
    }
    if (!collector().usage().isEmpty())
        return {}; // the filter leaves them out
    return {tr("No usage was read yet"),
            tr("Each computer asks Claude Code, Codex and Antigravity how much of an account's "
               "plan is used while a session of that account is at work there. \"Account Usage\" "
               "in the Collector Settings of the computer turns this on and off."),
            false};
}

} // namespace highraven
