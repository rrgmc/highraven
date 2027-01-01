// Copied from src/ui/RootTabBar.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/DashboardTabBar.h"

#include "dashboard/Dashboard.h"
#include "dashboard/layout/DragMime.h"
#include "dashboard/layout/DropOverlay.h"
#include "look/ColorDot.h"
#include "look/MacLook.h"
#include "look/PlainText.h"

#include <QContextMenuEvent>
#include <QHoverEvent>
#include <QMenu>
#include <QMetaMethod>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleOptionTab>

#include <utility>

namespace highraven
{

namespace
{

// What the tab of a page holds, where that of a dashboard holds its ID as a text.
struct PageId {
    QString id;
};

constexpr int separatorGap = 12;
constexpr int separatorInset = 7;
constexpr int separatorAlpha = 90;
constexpr int tabLineAlpha = 45;
constexpr int widestTitle = 180; // of a page, which can be a sentence

} // namespace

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
    updateSeparator();
    return at;
}

namespace
{

// An & in a name is no shortcut.
QString plainTabText(QString text)
{
    return text.replace(QLatin1Char('&'), QLatin1String("&&"));
}

} // namespace

void DashboardTabBar::showDetails(int index, const Dashboard &dashboard)
{
    setTabText(index, plainTabText(dashboard.name));
    setTabToolTip(index, dialogs::plainToolTip(dashboard.name));
    setTabIcon(index, icons::colorDot(QColor(dashboard.color)));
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
    for (int i = 0; i < count(); ++i) {
        if (const QString id = dashboardAt(i); !id.isEmpty())
            ids << id;
    }
    return ids;
}

int DashboardTabBar::addPage(const QString &id)
{
    const bool blocked = blockSignals(true); // until the tab knows its page
    const int at = addTab(QString());
    setTabData(at, QVariant::fromValue(PageId{id}));
    blockSignals(blocked);
    updateSeparator();
    return at;
}

void DashboardTabBar::showPageDetails(int index, const QString &title, const QIcon &icon)
{
    // Cut here, as the style cuts the text of a tab that is narrower than it asked for at both
    // ends.
    setTabText(index, plainTabText(fontMetrics().elidedText(title, Qt::ElideRight, widestTitle)));
    setTabToolTip(index, dialogs::plainToolTip(title));
    setTabIcon(index, icon);
}

QString DashboardTabBar::pageAt(int index) const
{
    return tabData(index).value<PageId>().id;
}

int DashboardTabBar::indexOfPage(const QString &id) const
{
    for (int i = 0; i < count(); ++i) {
        if (!id.isEmpty() && pageAt(i) == id)
            return i;
    }
    return -1;
}

QStringList DashboardTabBar::pages() const
{
    QStringList ids;
    for (int i = 0; i < count(); ++i) {
        if (const QString id = pageAt(i); !id.isEmpty())
            ids << id;
    }
    return ids;
}

bool DashboardTabBar::startsPages(int index) const
{
    return index > 0 && !pageAt(index).isEmpty() && pageAt(index - 1).isEmpty();
}

// The line is after the TabStrip of Mirante Pages: the first page's tab is wider, and is drawn
// right of the gap.
QSize DashboardTabBar::tabSizeHint(int index) const
{
    QSize size = QTabBar::tabSizeHint(index);
    if (startsPages(index))
        size.rwidth() += separatorGap;
    return size;
}

void DashboardTabBar::initStyleOption(QStyleOptionTab *option, int tabIndex) const
{
    QTabBar::initStyleOption(option, tabIndex);
    if (startsPages(tabIndex))
        option->rect.setLeft(option->rect.left() + separatorGap);
}

// Lays the tabs out again when the line is left of another one: a tab keeps its width otherwise.
void DashboardTabBar::updateSeparator()
{
    int at = -1;
    for (int i = 0; i < count() && at < 0; ++i) {
        if (startsPages(i))
            at = i;
    }
    if (std::exchange(m_separatorAt, at) != at)
        setElideMode(elideMode());
}

void DashboardTabBar::tabRemoved(int index)
{
    QTabBar::tabRemoved(index);
    updateSeparator();
}

bool DashboardTabBar::standsOut(int index) const
{
    return index == currentIndex() || index == m_hovered;
}

bool DashboardTabBar::event(QEvent *event)
{
    // macOS does not mark the tab under the mouse.
    if (!desktop::macLook()) {
        int hovered = m_hovered;
        if (event->type() == QEvent::HoverEnter || event->type() == QEvent::HoverMove)
            hovered = tabAt(static_cast<QHoverEvent *>(event)->position().toPoint());
        else if (event->type() == QEvent::HoverLeave)
            hovered = -1;
        if (std::exchange(m_hovered, hovered) != hovered)
            update(); // the lines at both of its sides
    }
    return QTabBar::event(event);
}

void DashboardTabBar::paintEvent(QPaintEvent *event)
{
    QTabBar::paintEvent(event);
    QPainter painter(this);
    for (int i = 1; i < count(); ++i) {
        const bool isStrong = i == m_separatorAt;
        if (!isStrong && (standsOut(i - 1) || standsOut(i)))
            continue;
        const QRect tab = tabRect(i);
        QColor line = palette().color(QPalette::WindowText);
        line.setAlpha(isStrong ? separatorAlpha : tabLineAlpha);
        painter.setPen(line);
        const int x = tab.left() + (isStrong ? separatorGap / 2 : 0);
        painter.drawLine(x, tab.top() + separatorInset, x, tab.bottom() - separatorInset);
    }
}

// A tab that was let go on the wrong side of the line goes back to its own.
void DashboardTabBar::putPagesLast()
{
    int place = 0;
    for (int i = 0; i < count(); ++i) {
        if (!pageAt(i).isEmpty())
            continue;
        if (i != place)
            moveTab(i, place);
        ++place;
    }
    updateSeparator();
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
    putPagesLast();
}

void DashboardTabBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int index = tabAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0) {
        if (!dashboardAt(index).isEmpty())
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
        if (!isSignalConnected(QMetaMethod::fromSignal(signal)))
            return;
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
    if (!pageAt(index).isEmpty()) {
        menu->addSeparator();
        emit pageMenuWanted(index, menu);
        add(tr("Close Tab"), &DashboardTabBar::tabCloseRequested);
    } else if (index >= 0) {
        menu->addSeparator();
        add(tr("Edit Dashboard..."), &DashboardTabBar::detailsRequested);
        add(tr("Dashboard Filter..."), &DashboardTabBar::filterRequested);
        add(tr("Duplicate Dashboard"), &DashboardTabBar::duplicateRequested);
        add(tr("Detach into Window"), &DashboardTabBar::detachRequested);
        add(tr("Export..."), &DashboardTabBar::exportRequested);
        add(tr("Close Tab"), &DashboardTabBar::tabCloseRequested);
    }
    menu->addSeparator();
    add(tr("All Dashboards..."), &DashboardTabBar::listRequested);
    if (menu->isEmpty())
        delete menu;
    else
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
    int index = tabAt(event->position().toPoint());
    if (dashboardAt(index).isEmpty()) // a page takes no panel
        index = -1;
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
