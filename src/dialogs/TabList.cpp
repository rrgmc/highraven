// The idea is that of TabWidget::enableTabList of ecapplog, mine too.
#include "dialogs/TabList.h"

#include <QEvent>
#include <QMenu>
#include <QTabBar>
#include <QTabWidget>

namespace highraven
{

using namespace Qt::StringLiterals;

TabList::TabList(QTabBar *bar, QWidget *parent) : QToolButton(parent), m_bar(bar)
{
    setObjectName(u"tabList"_s);
    setArrowType(Qt::DownArrow);
    setAutoRaise(true);
    setFocusPolicy(Qt::TabFocus);
    setToolTip(tr("List all tabs"));
    setAccessibleName(toolTip());
    hide();
    connect(this, &QToolButton::clicked, this, &TabList::openList);
    connect(this, &TabList::neededChanged, this, &QWidget::setVisible);
    bar->installEventFilter(this);
    look();
}

void TabList::addTo(QTabWidget *tabs)
{
    auto *list = new TabList(tabs->tabBar(), tabs);
    // By now it shows or is hidden, and this has Qt lay the tabs out again.
    connect(list, &TabList::neededChanged, tabs, [tabs, list](bool isNeeded) {
        tabs->setCornerWidget(isNeeded ? list : nullptr, Qt::TopRightCorner);
    });
}

bool TabList::eventFilter(QObject *watched, QEvent *event)
{
    // All that makes the arrows come or go leads to a repaint. It is later, as this changes the
    // room that the tabs have.
    if (event->type() == QEvent::Paint && !m_willLook) {
        m_willLook = true;
        QMetaObject::invokeMethod(
            this,
            [this] {
                m_willLook = false;
                look();
            },
            Qt::QueuedConnection);
    }
    return QToolButton::eventFilter(watched, event);
}

void TabList::look()
{
    const auto *arrow =
        m_bar->findChild<QToolButton *>(u"ScrollRightButton"_s, Qt::FindDirectChildrenOnly);
    const bool isNeeded = arrow && !arrow->isHidden() && m_bar->count() > 1;
    if (isNeeded == m_isNeeded)
        return;
    m_isNeeded = isNeeded;
    emit neededChanged(isNeeded);
}

void TabList::openList()
{
    auto *menu = new QMenu(this);
    menu->setObjectName(u"tabListMenu"_s);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (int i = 0; i < m_bar->count(); ++i) {
        const QString text = m_bar->tabText(i); // an & in it is written as menus want it
        QAction *action = menu->addAction(m_bar->tabIcon(i), text);
        action->setIconVisibleInMenu(true);
        action->setCheckable(true);
        action->setChecked(i == m_bar->currentIndex());
        connect(action, &QAction::triggered, m_bar, [bar = m_bar, i, text] {
            if (bar->tabText(i) == text) // the tabs may have changed while it was open
                bar->setCurrentIndex(i);
        });
    }
    menu->popup(mapToGlobal(rect().bottomLeft()));
}

} // namespace highraven
