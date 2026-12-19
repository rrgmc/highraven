#include "ui/panels/ActivityPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/ActivityDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionWindows.h"

namespace highraven
{

using namespace Qt::StringLiterals;

ActivityPanel::ActivityPanel(const PanelServices &services, QWidget *parent)
    : DataPanel(services, parent), m_model(new ActivityModel(services.data, this))
{
    m_model->setActive(false); // until it is shown
    auto *view = new RowListView(
        m_model, new ActivityDelegate(*m_model, ActivityDelegate::Names::Shown, this), this);
    view->setObjectName(u"activityList"_s);
    view->setAccessibleName(tr("Activity"));
    setList(view);
    setFocusProxy(view);

    const auto open = [this](const QModelIndex &index) {
        if (const ActivityRow *row = m_model->at(index); row && !row->isDay())
            this->services().windows.open(row->entry.sessionId);
    };
    connect(view, &RowListView::rowOpened, this, open);
    connect(view, &RowListView::returnPressed, this, open);
    connect(m_model, &ActivityModel::changed, this, &ActivityPanel::updateState);
}

void ActivityPanel::setSettings(const QJsonObject &settings)
{
    m_settings = FilterSettings::fromJson(settings);
    m_model->setFilter(m_settings.filter);
    updateState();
}

void ActivityPanel::editSettings()
{
    PanelSettingsDialog dialog(collector(), m_settings.filter, window());
    if (dialog.exec() != QDialog::Accepted)
        return;
    m_settings.filter = dialog.filter();
    m_model->setFilter(m_settings.filter);
    updateState();
    emit settingsChanged();
}

DataPanel::Message ActivityPanel::emptyMessage() const
{
    if (m_settings.filter.isEmpty())
        return {tr("Nothing happened yet"), {}, false};
    return {tr("Nothing matches the filter"), texts::filter(m_settings.filter), true};
}

} // namespace highraven
