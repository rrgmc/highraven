#include "ExampleWindow.h"

#include "ExampleDashboards.h"
#include "dashboard/DashboardDialog.h"
#include "dashboard/DashboardTabBar.h"
#include "dashboard/EditBar.h"
#include "dashboard/PanelTypeList.h"
#include "look/LineIcons.h"
#include "look/TabList.h"

#include <QHBoxLayout>
#include <QPushButton>
#include <QStackedWidget>
#include <QStatusBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace example
{

using highraven::Dashboard;
using highraven::DashboardPage;
using highraven::DashboardStore;
using highraven::DashboardTabBar;
using highraven::LockState;

ExampleWindow::ExampleWindow(ExampleDashboards &dashboards, QWidget *parent)
    : QMainWindow(parent), m_services(dashboards.services())
{
    resize(900, 560);
    m_stack = new QStackedWidget;
    buildTabs();
    buildEditBar();

    auto *newButton = new QToolButton;
    newButton->setObjectName(QStringLiteral("newDashboard"));
    newButton->setText(tr("New Dashboard"));
    newButton->setAutoRaise(true);
    connect(newButton, &QToolButton::clicked, this, &ExampleWindow::newDashboard);
    m_edit = new QToolButton;
    m_edit->setObjectName(QStringLiteral("editLayout"));
    m_edit->setText(tr("Edit Layout"));
    m_edit->setCheckable(true);
    m_edit->setAutoRaise(true);
    connect(m_edit, &QToolButton::clicked, this,
            [this](bool isOn) { m_services.locks.setUnlocked(current(), isOn); });

    auto *row = new QHBoxLayout;
    row->setContentsMargins(6, 6, 6, 0);
    row->addWidget(m_tabs);
    row->addWidget(new highraven::TabList(m_tabs, this)); // shows while the tabs do not all fit
    row->addWidget(newButton);
    row->addStretch(1);
    row->addWidget(m_edit);

    auto *central = new QWidget;
    auto *column = new QVBoxLayout(central);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(4);
    column->addLayout(row);
    column->addWidget(m_editBar);
    column->addWidget(m_stack, 1);
    setCentralWidget(central);

    // Every change goes through the store or the locks, whoever makes it. The window follows them.
    connect(&m_services.store, &DashboardStore::detailsChanged, this, [this](const QString &id) {
        m_tabs->showDetails(m_tabs->indexOf(id), *m_services.store.find(id));
    });
    connect(&m_services.store, &DashboardStore::failed, this,
            [this](const QString &message) { statusBar()->showMessage(message); });
    connect(&m_services.locks, &LockState::changed, this, &ExampleWindow::showEditing);

    // The files that cannot be used stay as they are.
    if (const QStringList unreadable = m_services.store.unreadable(); !unreadable.isEmpty())
        statusBar()->showMessage(unreadable.join(QLatin1Char(' ')));

    for (const Dashboard &dashboard : m_services.store.dashboards())
        m_tabs->insertDashboard(m_tabs->count(), dashboard);
    if (m_tabs->count() == 0)
        newDashboard();
    showCurrent();
}

void ExampleWindow::buildTabs()
{
    m_tabs = new DashboardTabBar;
    // In this app each dashboard always has its tab.
    m_tabs->setTabsClosable(false);
    connect(m_tabs, &DashboardTabBar::currentChanged, this, &ExampleWindow::showCurrent);
    connect(m_tabs, &DashboardTabBar::tabMoved, this,
            [this] { m_services.store.reorder(m_tabs->dashboards()); });
    // The menu of a tab has the commands that are connected here, and no others.
    connect(m_tabs, &DashboardTabBar::newRequested, this, &ExampleWindow::newDashboard);
    connect(m_tabs, &DashboardTabBar::detailsRequested, this, [this](int index) {
        highraven::DashboardDialog::edit(m_services.store, m_tabs->dashboardAt(index), this);
    });
    connect(m_tabs, &DashboardTabBar::duplicateRequested, this,
            [this](int index) { addTab(m_services.store.duplicate(m_tabs->dashboardAt(index))); });
}

// Shows while the layout is being edited. The library has the bar, and the app its buttons.
void ExampleWindow::buildEditBar()
{
    m_editBar = new highraven::EditBar;
    m_add = new QToolButton;
    m_add->setObjectName(QStringLiteral("addPanel"));
    m_add->setText(tr("Add Panel"));
    m_add->setIcon(highraven::icons::icon(highraven::icons::LineIcon::AddPanel));
    m_add->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_add->setAutoRaise(true);
    connect(m_add, &QToolButton::clicked, this, &ExampleWindow::chooseNewPanel);
    auto *undo = new QToolButton;
    undo->setText(tr("Undo"));
    undo->setAutoRaise(true);
    connect(undo, &QToolButton::clicked, this, [this] { m_services.store.undo(current()); });
    auto *done = new QPushButton(tr("Done"));
    connect(done, &QPushButton::clicked, this, [this] { m_services.locks.lock(); });
    m_editBar->row()->addWidget(m_add);
    m_editBar->row()->addWidget(undo);
    m_editBar->row()->addWidget(done);
}

QString ExampleWindow::current() const
{
    return m_tabs->dashboardAt(m_tabs->currentIndex());
}

void ExampleWindow::newDashboard()
{
    Dashboard dashboard; // its layout is one empty cell
    dashboard.name = m_services.store.freeName(tr("Dashboard"));
    const QString id = m_services.store.add(dashboard);
    addTab(id);
    m_services.locks.setUnlocked(id, true); // the next thing to do is to add a panel
}

// At its place in the store, as a copy goes beside the original.
void ExampleWindow::addTab(const QString &dashboard)
{
    const auto &all = m_services.store.dashboards();
    const auto found = std::ranges::find(all, dashboard, &Dashboard::id);
    if (found == all.end())
        return;
    m_tabs->setCurrentIndex(m_tabs->insertDashboard(int(found - all.begin()), *found));
    showCurrent();
}

void ExampleWindow::showCurrent()
{
    const QString id = current();
    if (id.isEmpty())
        return;
    // Going to another dashboard ends editing.
    if (!m_services.locks.isUnlocked(id))
        m_services.locks.lock();
    // A page is made when it is first shown. From then on it follows the store by itself.
    DashboardPage *&page = m_pages[id];
    if (!page) {
        page = new DashboardPage(m_services, id);
        m_stack->addWidget(page);
    }
    m_stack->setCurrentWidget(page);
    showEditing();
}

void ExampleWindow::showEditing()
{
    const bool isEditing = m_services.locks.isUnlocked(current());
    m_edit->setChecked(isEditing);
    m_editBar->setVisible(isEditing);
}

void ExampleWindow::chooseNewPanel()
{
    DashboardPage *page = m_pages.at(current());
    auto *popup = new highraven::PanelTypePopup(m_services.registry, this); // deletes itself
    // A click puts the panel in an empty cell, or beside the largest one. A drag puts it anywhere.
    connect(popup, &highraven::PanelTypePopup::picked, page, &DashboardPage::addPanel);
    connect(popup, &highraven::PanelTypePopup::dragStarted, page,
            [this, page](const QString &type) { m_services.editor.dragNewPanel(page, type); });
    popup->showUnder(m_add);
}

} // namespace example
