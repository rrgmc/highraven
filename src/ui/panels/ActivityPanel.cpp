#include "ui/panels/ActivityPanel.h"

#include "ui/data/Texts.h"
#include "ui/rows/ActivityDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/SessionWindows.h"

namespace highraven
{

using namespace Qt::StringLiterals;

ActivityPanel::ActivityPanel(const PanelServices &services, QWidget *parent)
    : ActivityPanel(services, ActivityModel::Shows::Everything, parent)
{
}

ActivityPanel::ActivityPanel(const PanelServices &services, ActivityModel::Shows shows,
                             QWidget *parent)
    : DataPanel(services, parent),
      m_model(new ActivityModel(services.data, shows, this)),
      m_delegate(new ActivityDelegate(*m_model, this))
{
    m_model->setActive(false); // until it is shown
    auto *view = m_view = new RowListView(m_model, m_delegate, this);
    const bool isOfNotices = shows == ActivityModel::Shows::Notices;
    view->setObjectName(isOfNotices ? u"notificationList"_s : u"activityList"_s);
    view->setAccessibleName(isOfNotices ? tr("Notifications") : tr("Activity"));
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
    m_delegate->setColumns(m_settings.columns);
    m_view->viewport()->update();
    updateState();
}

DataPanel::Message ActivityPanel::emptyMessage() const
{
    if (m_settings.filter.isEmpty())
        return {tr("Nothing happened yet"), {}, false};
    return {tr("Nothing matches the filter"), texts::filter(m_settings.filter), true};
}

} // namespace highraven
