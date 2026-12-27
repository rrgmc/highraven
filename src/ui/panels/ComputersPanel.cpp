#include "ui/panels/ComputersPanel.h"

#include "ui/data/ComputersModel.h"
#include "ui/rows/ComputersDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/ComputersSettingsDialog.h"

namespace highraven
{

using namespace Qt::StringLiterals;

namespace
{

// What counts here of a filter over sessions.
SessionFilter ofMachines(const SessionFilter &filter)
{
    SessionFilter own;
    own.machine = filter.machine;
    return own;
}

} // namespace

ComputersPanel::ComputersPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_model(new ComputersModel(services.data, this))
{
    m_view = new RowListView(m_model, new ComputersDelegate(*m_model, this), this);
    m_view->setObjectName(u"computersList"_s);
    m_view->setAccessibleName(tr("Computers"));
    setList(m_view);
    setFocusProxy(m_view);
    connect(m_model, &ComputersModel::changed, this, [this] {
        m_view->viewport()->update(); // the ages
        updateState();
    });
}

void ComputersPanel::setSettings(const QJsonObject &settings)
{
    m_settings = FilterSettings::fromJson(settings);
    m_settings.filter = ofMachines(m_settings.filter);
    applyFilter();
    updateState();
}

void ComputersPanel::setOuterFilters(const QJsonObject &dashboard, const QJsonObject &quick)
{
    DataPanel::setOuterFilters(ofMachines(SessionFilter::fromJson(dashboard)).toJson(),
                               ofMachines(SessionFilter::fromJson(quick)).toJson());
}

void ComputersPanel::edit()
{
    ComputersSettingsDialog dialog(collector(), m_settings, window(), look());
    if (dialog.exec() != QDialog::Accepted)
        return;
    setSettings(dialog.settings().toJson());
    emit settingsChanged();
    if (dialog.look())
        changeLook(*dialog.look());
}

void ComputersPanel::applyFilter()
{
    m_model->setFilter(wholeFilter());
}

void ComputersPanel::setActive(bool active)
{
    m_model->setActive(active);
}

bool ComputersPanel::isEmpty() const
{
    return m_model->rowCount() == 0;
}

bool ComputersPanel::isLoaded() const
{
    return collector().machineLoadsState() != CollectorData::PartState::Loading;
}

DataPanel::Message ComputersPanel::emptyMessage() const
{
    if (collector().machineLoadsState() == CollectorData::PartState::Failed)
        return {tr("How busy the computers are cannot be loaded"), {}, false};
    if (!collector().machineLoads().isEmpty())
        return {}; // the filter leaves them out
    return {tr("No computer has said yet how busy it is"),
            tr("Each computer sends its CPU and memory use every 30 seconds. \"Send the CPU and "
               "memory use of this computer\" in the Collector Settings of the computer turns this "
               "on and off."),
            false};
}

} // namespace highraven
