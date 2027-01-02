#include "ui/dashboard/PageTabs.h"

#include "mirante/dashboard/DashboardTabBar.h"

#include <QMenu>
#include <QStackedWidget>

#include <utility>

namespace highraven
{

PageTabs::PageTabs(mirante::DashboardTabBar *tabs, QStackedWidget *stack, QObject *parent)
    : QObject(parent), m_tabs(tabs), m_stack(stack)
{
    connect(tabs, &mirante::DashboardTabBar::pageMenuWanted, this, [this](int index, QMenu *menu) {
        if (const QWidget *shown = page(m_tabs->pageAt(index)))
            menu->addActions(shown->actions());
    });
}

void PageTabs::open(const QString &id, QWidget *page)
{
    m_pages.insert(id, page);
    m_stack->addWidget(page);
    const auto tell = [this, id, page] {
        if (const int index = m_tabs->indexOfPage(id); index >= 0)
            m_tabs->showPageDetails(index, page->windowTitle(), page->windowIcon());
    };
    connect(page, &QWidget::windowTitleChanged, this, tell);
    connect(page, &QWidget::windowIconChanged, this, tell);
    m_tabs->addPage(id);
    tell();
    show(id);
}

bool PageTabs::show(const QString &id)
{
    const int index = m_tabs->indexOfPage(id);
    if (index < 0)
        return false;
    m_tabs->setCurrentIndex(index);
    look(); // the first tab of all is the current one without a signal
    emit frontWanted();
    if (QWidget *shown = page(id))
        shown->setFocus();
    return true;
}

void PageTabs::close(const QString &id)
{
    const int index = m_tabs->indexOfPage(id);
    if (index < 0)
        return;
    const QPointer<QWidget> gone = m_pages.take(id);
    // By itself the row goes to the last of the dashboards, not to the one that was shown last.
    if (index == m_tabs->currentIndex() && m_pages.isEmpty()) {
        if (const int back = m_tabs->indexOf(m_lastDashboard); back >= 0)
            m_tabs->setCurrentIndex(back);
    }
    m_tabs->removeTab(m_tabs->indexOfPage(id));
    if (gone) {
        gone->disconnect(this);
        m_stack->removeWidget(gone);
        gone->hide();
        gone->deleteLater(); // it may be what asked for it
    }
    emit closed(id);
}

QStringList PageTabs::ids() const
{
    return m_tabs->pages();
}

QString PageTabs::current() const
{
    return m_tabs->pageAt(m_tabs->currentIndex());
}

void PageTabs::setInSight(bool isInSight)
{
    if (std::exchange(m_isInSight, isInSight) != isInSight)
        emit inSightChanged(isInSight);
}

void PageTabs::setLimits(const PageLimits &limits)
{
    if (std::exchange(m_limits, limits) != limits)
        emit limitsChanged();
}

void PageTabs::look()
{
    if (const QString dashboard = m_tabs->dashboardAt(m_tabs->currentIndex()); !dashboard.isEmpty())
        m_lastDashboard = dashboard;
    const QString now = current();
    if (std::exchange(m_current, now) != now)
        emit currentChanged();
}

} // namespace highraven
