// Copied from src/ui/DetachedWindow.cpp of mirante-core (https://github.com/rrgmc/mirante-core),
// and adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "ui/dashboard/DetachedWindow.h"

#include "platform/gui/Desktop.h"
#include "ui/AppToolBar.h"
#include "ui/WindowMenu.h"
#include "ui/dashboard/DashboardActions.h"
#include "ui/dashboard/ToolRow.h"
#include "ui/style/Icons.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace highraven
{

DetachedWindow::DetachedWindow(const DashboardServices &services, DashboardPage *page,
                               QAction *quit, QAction *about)
    : m_dashboard(page->dashboard()), m_actions(new DashboardActions(services, this)), m_page(page)
{
    setObjectName(QStringLiteral("detachedWindow"));
    resize(1000, 700);

    auto *putBack = new QAction(tr("Put Back"), this);
    putBack->setIcon(icons::icon(icons::Icon::PutBack));
    putBack->setIconVisibleInMenu(false);
    putBack->setToolTip(tr("Put this dashboard back in the main window"));
    putBack->setShortcut(QKeySequence::Close);
    connect(putBack, &QAction::triggered, this, &QWidget::close);
    m_putBack = putBack;

    QMenu *file = menuBar()->addMenu(tr("&File"));
    m_file = file;
    file->addAction(m_actions->exportFile());
    file->addSeparator();
    file->addAction(putBack);
    file->addAction(quit);
    // It shows in the app's menu, which macOS makes from the menu bar of the window in front.
    if (desktop::macLook())
        file->addAction(about);
    m_actions->fillEditMenu(menuBar()->addMenu(tr("&Edit")));
    QMenu *dashboard = menuBar()->addMenu(tr("&Dashboard"));
    m_actions->fillDashboardMenu(dashboard);
    dashboard->addSeparator();
    dashboard->addAction(m_actions->details());
    dashboard->addAction(m_actions->duplicate());
    connect(m_actions, &DashboardActions::duplicateRequested, this,
            &DetachedWindow::duplicateRequested);
    addMacWindowMenu(this);

    if (services.data) {
        m_toolBar = new AppToolBar(*services.data, services.registry, this);
        addToolBar(Qt::TopToolBarArea, m_toolBar);
        addToolBarBreak(Qt::TopToolBarArea);
    }
    auto *tools = new ToolRow(this);
    auto *button = new QToolButton(tools);
    button->setObjectName(QStringLiteral("putBackButton"));
    button->setDefaultAction(putBack);
    button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    button->setAutoRaise(true);
    button->setIconSize(QSize(18, 18));
    tools->row()->addWidget(button);
    tools->row()->addStretch(1);
    tools->row()->addWidget(m_actions->makeButtons(tools));

    auto *central = new QWidget(this);
    auto *column = new QVBoxLayout(central);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(m_actions->makeEditBar(central));
    column->addWidget(page, 1);
    setCentralWidget(central);
    page->show();
    m_actions->setPage(page);
}

void DetachedWindow::addStayOnTop(QAction *action)
{
    m_file->insertAction(m_putBack, action);
    if (m_toolBar)
        m_toolBar->addCommand(action);
}

DashboardPage *DetachedWindow::takePage()
{
    DashboardPage *page = m_page;
    if (!page)
        return nullptr;
    m_page.clear();
    m_actions->setPage(nullptr);
    centralWidget()->layout()->removeWidget(page);
    page->setParent(nullptr);
    return page;
}

void DetachedWindow::closeEvent(QCloseEvent *event)
{
    event->accept();
    emit closed(m_dashboard);
}

} // namespace highraven
