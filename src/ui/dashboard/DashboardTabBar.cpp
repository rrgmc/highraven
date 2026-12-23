// Copied from src/ui/RootTabBar.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "ui/dashboard/DashboardTabBar.h"

#include "dialogs/PlainText.h"
#include "ui/dashboard/Dashboard.h"
#include "ui/layout/DragMime.h"
#include "ui/layout/DropOverlay.h"
#include "ui/style/Icons.h"

#include <QContextMenuEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>

namespace highraven
{

DashboardTabBar::DashboardTabBar(QWidget *parent) : QTabBar(parent)
{
    setObjectName(QStringLiteral("dashboardTabs"));
    setAccessibleName(tr("Dashboards"));
    setTabsClosable(true);
    setDrawBase(false);
    setExpanding(false);
    setUsesScrollButtons(true);
    setElideMode(Qt::ElideRight);
    setMovable(true);
    setAcceptDrops(true);
    setFocusPolicy(Qt::TabFocus);
    // As wide as its tabs, and narrower when there is no room.
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);

    m_open.setSingleShot(true);
    m_open.setInterval(DropOverlay::tabOpenDelay);
    connect(&m_open, &QTimer::timeout, this, [this] { setCurrentIndex(m_held); });
}

int DashboardTabBar::insertDashboard(int index, const Dashboard &dashboard)
{
    const bool blocked = blockSignals(true); // until the tab knows its dashboard
    const int at = insertTab(index, QString());
    setTabData(at, dashboard.id);
    showDetails(at, dashboard);
    blockSignals(blocked);
    return at;
}

void DashboardTabBar::showDetails(int index, const Dashboard &dashboard)
{
    // An & in a name is no shortcut.
    QString text = dashboard.name;
    text.replace(QLatin1Char('&'), QLatin1String("&&"));
    setTabText(index, text);
    setTabToolTip(index, dialogs::plainToolTip(dashboard.name));
    setTabIcon(index, icons::colourDot(QColor(dashboard.colour)));
}

QString DashboardTabBar::dashboardAt(int index) const
{
    return tabData(index).toString();
}

int DashboardTabBar::indexOf(const QString &dashboard) const
{
    for (int i = 0; i < count(); ++i) {
        if (dashboardAt(i) == dashboard)
            return i;
    }
    return -1;
}

QStringList DashboardTabBar::dashboards() const
{
    QStringList ids;
    for (int i = 0; i < count(); ++i)
        ids << dashboardAt(i);
    return ids;
}

// Room for the scroll buttons and a little of a tab, but never more than all of the tabs take.
QSize DashboardTabBar::minimumSizeHint() const
{
    if (count() == 0)
        return {0, QTabBar::minimumSizeHint().height()};
    return QTabBar::minimumSizeHint().boundedTo(sizeHint());
}

// A middle click on a tab closes it, as in web browsers.
void DashboardTabBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::MiddleButton) {
        const int index = tabAt(event->position().toPoint());
        if (index >= 0)
            emit tabCloseRequested(index);
        return;
    }
    QTabBar::mouseReleaseEvent(event);
}

void DashboardTabBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int index = tabAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0) {
        emit detailsRequested(index);
        return;
    }
    QTabBar::mouseDoubleClickEvent(event);
}

void DashboardTabBar::contextMenuEvent(QContextMenuEvent *event)
{
    const int index = tabAt(event->pos());
    auto *menu = new QMenu(this);
    menu->setObjectName(QStringLiteral("dashboardTabMenu"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    // Queued: a command may take the tab away, or open a dialog.
    // A default capture: clang warns about a named `index` that one of the branches does not use.
    const auto add = [&](const QString &text, auto signal) {
        connect(
            menu->addAction(text), &QAction::triggered, this,
            [=, this] {
                if constexpr (std::is_invocable_v<decltype(signal), DashboardTabBar *, int>)
                    emit(this->*signal)(index);
                else
                    emit(this->*signal)();
            },
            Qt::QueuedConnection);
    };
    add(tr("New Dashboard"), &DashboardTabBar::newRequested);
    add(tr("New Standard Dashboard"), &DashboardTabBar::newStandardRequested);
    if (index >= 0) {
        menu->addSeparator();
        add(tr("Edit Dashboard..."), &DashboardTabBar::detailsRequested);
        if (m_isFilterable)
            add(tr("Dashboard Filter..."), &DashboardTabBar::filterRequested);
        add(tr("Duplicate Dashboard"), &DashboardTabBar::duplicateRequested);
        add(tr("Detach into Window"), &DashboardTabBar::detachRequested);
        add(tr("Export..."), &DashboardTabBar::exportRequested);
        add(tr("Close Tab"), &DashboardTabBar::tabCloseRequested);
    }
    menu->addSeparator();
    add(tr("All Dashboards..."), &DashboardTabBar::listRequested);
    menu->popup(event->globalPos());
}

void DashboardTabBar::dragEnterEvent(QDragEnterEvent *event)
{
    if (event->mimeData()->hasFormat(QLatin1String(dragMimeType)))
        event->accept();
}

void DashboardTabBar::dragMoveEvent(QDragMoveEvent *event)
{
    event->ignore(); // nothing drops here
    const int index = tabAt(event->position().toPoint());
    if (index == m_held && (m_open.isActive() || index == currentIndex()))
        return;
    m_held = index;
    if (index >= 0 && index != currentIndex())
        m_open.start();
    else
        m_open.stop();
}

void DashboardTabBar::dragLeaveEvent(QDragLeaveEvent * /*event*/)
{
    m_held = -1;
    m_open.stop();
}

} // namespace highraven
