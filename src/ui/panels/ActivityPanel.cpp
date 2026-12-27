#include "ui/panels/ActivityPanel.h"

#include "ui/rows/ActivityDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/SessionCommands.h"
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
      m_delegate(new ActivityDelegate(*m_model, services.data, this))
{
    m_model->setActive(false); // until it is shown
    m_view = new RowListView(m_model, m_delegate, this);
    const bool isOfNotices = shows == ActivityModel::Shows::Notices;
    m_view->setObjectName(isOfNotices ? u"notificationList"_s : u"activityList"_s);
    m_view->setAccessibleName(isOfNotices ? tr("Notifications") : tr("Activity"));
    setList(m_view);
    setFocusProxy(m_view);

    connect(m_view, &RowListView::rowOpened, this, &ActivityPanel::open);
    connect(m_view, &RowListView::returnPressed, this, &ActivityPanel::open);
    connect(m_view, &RowListView::middleClicked, this, &ActivityPanel::openAtMiddleClick);
    connect(&services.data, &CollectorData::looksChanged, m_view->viewport(),
            qOverload<>(&QWidget::update));
    connect(m_model, &ActivityModel::changed, this, &ActivityPanel::updateState);
}

void ActivityPanel::open(const QModelIndex &index)
{
    const ActivityRow *row = m_model->at(index);
    if (!row || row->isDay())
        return;
    const QString session = row->entry.sessionId;
    emit opening();
    if (m_goesToList)
        services().windows.show(session);
    else
        services().windows.open(session);
}

void ActivityPanel::openAtMiddleClick(const QModelIndex &index, Qt::KeyboardModifiers modifiers)
{
    const ActivityRow *row = m_model->at(index);
    if (row && !row->isDay() &&
        SessionCommands::openAtMiddleClick(collector(), row->entry.sessionId, modifiers))
        emit opening();
}

void ActivityPanel::openAtOneClick()
{
    m_goesToList = true;
    disconnect(m_view, &RowListView::rowOpened, this, &ActivityPanel::open);
    connect(m_view, &RowListView::clicked, this, &ActivityPanel::open);
}

void ActivityPanel::goToStart()
{
    m_view->selectionModel()->clear();
    m_view->scrollToTop();
}

void ActivityPanel::setSettings(const QJsonObject &settings)
{
    m_settings = FilterSettings::fromJson(settings);
    applyFilter();
    m_delegate->setColumns(m_settings.columns);
    m_view->viewport()->update();
    updateState();
}

DataPanel::Message ActivityPanel::emptyMessage() const
{
    if (wholeFilter().isEmpty())
        return {tr("Nothing happened yet"), {}, false};
    return {};
}

} // namespace highraven
