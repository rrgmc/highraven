#include "ui/MainWindow.h"

#include "mirante/dashboard/DashboardDialog.h"
#include "mirante/dashboard/DashboardDisplay.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/DashboardTabBar.h"
#include "mirante/dashboard/LayoutEditor.h"
#include "mirante/dashboard/layout/LockState.h"
#include "mirante/dashboard/panels/PanelRegistry.h"
#include "mirante/look/MacLook.h"
#include "mirante/look/MessageView.h"
#include "mirante/look/TabList.h"
#include "platform/core/Autostart.h"
#include "platform/core/PrivateFiles.h"
#include "platform/gui/Desktop.h"
#include "platform/gui/GlobalHotkey.h"
#include "platform/gui/WindowPlacement.h"
#include "ui/AppToolBar.h"
#include "ui/AppTray.h"
#include "ui/Banner.h"
#include "ui/CollectorCommands.h"
#include "ui/CollectorMenu.h"
#include "ui/DockCounts.h"
#include "ui/ForgeBanner.h"
#include "ui/HiddenBanner.h"
#include "ui/OfferBanner.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/WindowColor.h"
#include "ui/WindowMenu.h"
#include "ui/dashboard/DashboardActions.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/dashboard/DashboardFilterDialog.h"
#include "ui/dashboard/DashboardsDialog.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/dashboard/ListLayouts.h"
#include "ui/dashboard/PageTabs.h"
#include "ui/dashboard/SessionDashboardRules.h"
#include "ui/dashboard/ToolRow.h"
#include "ui/dashboard/UiState.h"
#include "ui/data/CollectorData.h"
#include "ui/rows/BusyMotion.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/TerminalShower.h"
#include "ui/style/Icons.h"

#include <highraven/Version.h>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <optional>
#include <utility>

namespace highraven
{

namespace
{

constexpr int saveDelayMs = 500;
const QString mainWindow = QStringLiteral("main");

// The name of a detached window's place in UiState.
QString windowOf(const QString &dashboard)
{
    return QStringLiteral("dashboard/") + dashboard;
}

// What the first start shows, and "New Standard Dashboard" makes (docs/design.md, "Dashboards").
mirante::Dashboard standardDashboard(const mirante::PanelRegistry &registry,
                                     const mirante::LayoutEditor &editor)
{
    const auto cell = [&registry](const char *type) {
        const QString id = QLatin1String(type);
        mirante::LayoutNode node;
        node.panel = mirante::Panel{
            mirante::newId(), id, QString(), registry.type(id).defaultSettings(), {}};
        return node;
    };
    mirante::LayoutNode tabs;
    tabs.kind = mirante::LayoutNode::Kind::Tabs;
    tabs.children = {cell("details"), cell("activity"), cell("hours")};
    for (const mirante::LayoutNode &tab : tabs.children)
        tabs.titles.push_back(editor.tabTitle(*tab.panel));
    mirante::Dashboard dashboard;
    dashboard.name = MainWindow::tr("Sessions");
    dashboard.layout.kind = mirante::LayoutNode::Kind::Split;
    dashboard.layout.dir = Qt::Horizontal;
    dashboard.layout.sizes = {2, 1};
    dashboard.layout.children = {cell("sessions"), tabs};
    return dashboard;
}

// Where a window was when it hid to the tray, and the screens there were then.
struct HiddenPlace {
    QRect geometry; // normalGeometry()
    Qt::WindowStates state;
    QString setup;
};

HiddenPlace placeOf(const QWidget *window)
{
    return {window->normalGeometry(),
            window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen),
            placement::currentSetup()};
}

// Puts a window that hid to the tray back where it hid, before it shows again. A monitor switched
// off or taken by a KVM switch leaves Windows, which pushes a window that no longer overlaps any
// screen onto the ones left. When the monitor returns, Windows moves back the shown windows but
// not the hidden ones. Qt follows the system's moves of a hidden window, so this is a real move.
// Not restoreGeometry(): it finds the screen by its index in QGuiApplication::screens(), which
// changes when a monitor leaves and returns. With other screens than at the hiding, the window
// keeper places the window for them instead.
void returnToPlace(QWidget *window, const HiddenPlace &place)
{
    if (!place.geometry.isValid() || place.setup != placement::currentSetup() ||
        !QGuiApplication::screenAt(place.geometry.center()))
        return;
    window->setGeometry(place.geometry);
    // setGeometry() ends the maximized state.
    window->setWindowState((window->windowState() & ~(Qt::WindowMaximized | Qt::WindowFullScreen)) |
                           place.state);
}

} // namespace

struct MainWindow::Private {
    struct Detached {
        DetachedWindow *window = nullptr;
        WindowKeeper *keeper = nullptr;
    };

    MainWindow *q = nullptr;
    AppPaths paths;
    const mirante::PanelRegistry &registry;
    mirante::DashboardStore store;
    UiState state;
    mirante::LockState locks;
    QString shown; // the current dashboard, as showCurrent() last saw it
    mirante::LayoutEditor editor;
    mirante::DashboardDisplay display;
    mirante::DashboardServices services;
    CollectorData *data = nullptr; // null without a collector

    std::map<QString, mirante::DashboardPage *> pages; // those of the tabs that were shown so far
    std::map<QString, Detached> windows;

    WindowKeeper *keeper = nullptr;
    QTimer saveSoon;
    UiSettings settings;
    std::unique_ptr<Autostart> autostart;
    Notices *notices = nullptr;
    std::unique_ptr<AppTray> tray;
    DockCounter *dock = nullptr; // on macOS, with a collector
    struct Hidden {
        QPointer<QWidget> window;
        HiddenPlace place;
    };
    QList<Hidden> hidden;                // the other windows that hid with this one
    std::optional<HiddenPlace> hidPlace; // where this one hid to the tray
    WId systemWindow = 0;                // the last one that Qt made for this
    bool appHidden = false;              // with Cmd+H, on macOS
    bool pendingStart = false;           // started hidden, and not shown yet
    bool detachedPending = false;        // state.detached has not been opened yet
    bool ending = false;                 // closing a detached window does not put it back any more

    DashboardActions *actions = nullptr;
    mirante::DashboardTabBar *tabs = nullptr;
    QStackedWidget *stack = nullptr;
    PageTabs *pageTabs = nullptr;
    WindowColor *windowColor = nullptr;
    QWidget *nothingOpen = nullptr;
    Banner *banner = nullptr;
    AppToolBar *appBar = nullptr;     // with a collector
    QAction *toolbarAction = nullptr; // View > Toolbar
    QAction *onTopAction = nullptr;   // the main window's; null where no program can do it
    DashboardsDialog *list = nullptr; // while it is open
    QAction *closeTabAction = nullptr;
    QAction *detachAction = nullptr;
    QAction *nextAction = nullptr;
    QAction *previousAction = nullptr;
    QAction *settingsAction = nullptr;
    QAction *quitAction = nullptr;
    QAction *aboutAction = nullptr;

    Private(MainWindow *window, const AppPaths &p, const mirante::PanelRegistry &r,
            CollectorData *collector)
        : q(window),
          paths(p),
          registry(r),
          store(p.dataFolder(App::Ui) + QStringLiteral("/dashboards"), sessionDashboardRules(),
                ensurePrivateFolder),
          state(p.dataFolder(App::Ui) + QStringLiteral("/state.json")),
          editor(store, r, MainWindow::tr("Show Session Count")),
          services{store, r, editor, locks, display},
          data(collector)
    {
        if (!data)
            return;
        const auto showQuickFilter = [this] {
            display.setQuickFilter(data->quickFilter().toJson());
        };
        showQuickFilter();
        connect(data, &CollectorData::quickFilterChanged, &display, showQuickFilter);
    }

    void load();
    void loadLayouts();
    // Null without a collector's data.
    SessionLayouts *layouts() const { return data ? &data->layouts() : nullptr; }
    void buildWindow();
    void buildMenus();
    WindowKeeper *keep(QWidget *window, const QString &name);
    QAction *action(const QString &text, const QKeySequence &key, std::function<void()> command);

    int addTab(const QString &id);
    void showCurrent();
    mirante::DashboardPage *pageOf(const QString &id); // made when it is first asked for
    void askToCloseTab(const QString &id);
    bool saveSettings();
    void dropPage(const QString &id);
    // The name, with a number when there is a dashboard of that name.
    QString detachedTitle(const mirante::Dashboard &dashboard) const;
    void saveState();
    // The toolbar of every window.
    void showToolbar(bool visible);
    // "Stay on Top" of the main window or a detached one, by its name in UiState.
    QAction *stayOnTopAction(QWidget *window, const QString &name);
    bool belongsOnTop(const QWidget *window) const;
    void applyOnTop();
    void lookIfInSight();
    void renewWindow();
    QString settingsFile() const
    {
        return paths.dataFolder(App::Ui) + QStringLiteral("/config.json");
    }
    bool canHide() const { return tray && tray->isShown(); }
    bool hideThis();
    void about();
};

// Before any list shows, and before a first dashboard is made: that one follows the default.
void MainWindow::Private::loadLayouts()
{
    SessionLayouts *all = layouts();
    if (!all)
        return;
    const QString problem = all->load(paths.dataFolder(App::Ui) + QStringLiteral("/layouts.json"));
    if (!problem.isEmpty())
        banner->say(MainWindow::tr("The session layouts could not be read, so every list looks as "
                                   "in the layout Full. The file is still there."),
                    problem);
}

void MainWindow::Private::load()
{
    store.load();
    if (!store.unreadable().isEmpty())
        banner->say(MainWindow::tr("%n dashboard(s) could not be read. The files are still there.",
                                   nullptr, int(store.unreadable().size())),
                    store.unreadable().join(QLatin1Char('\n')));
    loadLayouts();
    const bool known = state.load();
    if (store.dashboards().empty()) {
        state.open = {store.add(standardDashboard(registry, editor))};
        state.detached.clear();
    } else if (!known) {
        for (const mirante::Dashboard &dashboard : store.dashboards())
            state.open << dashboard.id;
    }
    if (appBar) {
        appBar->setVisible(state.toolbar);
        toolbarAction->setChecked(state.toolbar);
    }
    if (onTopAction)
        onTopAction->setChecked(state.onTop.contains(mainWindow));
    settings = UiSettings::load(settingsFile());
    busymotion::setWanted(settings.animatesWork);
    windowColor->setColor(settings.windowColor);
    if (data) {
        data->setGroupColors(settings.groupColors);
        connect(data, &CollectorData::groupColorsChanged, q, [this] { saveSoon.start(); });
        data->setFoldsBranches(state.foldsBranches);
        connect(data, &CollectorData::foldsBranchesChanged, q, [this] {
            state.foldsBranches = data->foldsBranches();
            saveSoon.start();
        });
        data->setFoldsSummaries(state.foldsSummaries);
        connect(data, &CollectorData::foldsSummariesChanged, q, [this] {
            state.foldsSummaries = data->foldsSummaries();
            saveSoon.start();
        });
        display.setHidesTitleBars(state.hidesTitleBars);
        connect(&display, &mirante::DashboardDisplay::hidesTitleBarsChanged, q, [this] {
            state.hidesTitleBars = display.hidesTitleBars();
            saveSoon.start();
        });
        display.setShowsHiddenTitleBars(state.showsHiddenTitleBars);
        connect(&display, &mirante::DashboardDisplay::showsHiddenTitleBarsChanged, q, [this] {
            state.showsHiddenTitleBars = display.showsHiddenTitleBars();
            saveSoon.start();
        });
    }
    const QStringList open = state.open;
    const QString current = state.current;
    for (const QString &id : open)
        addTab(id);
    if (const int index = tabs->indexOf(current); index >= 0)
        tabs->setCurrentIndex(index);
    showCurrent();
}

void MainWindow::Private::buildWindow()
{
    actions = new DashboardActions(services, data, q);
    connect(actions, &DashboardActions::duplicateRequested, q, &MainWindow::duplicateDashboard);

    if (data) {
        appBar = new AppToolBar(*data, registry, display, q);
        q->addToolBar(Qt::TopToolBarArea, appBar);
        q->addToolBarBreak(Qt::TopToolBarArea);
        connect(appBar, &AppToolBar::showRequested, q, [this] { showToolbar(true); });
    }
    auto *tools = new ToolRow(q);
    tabs = new mirante::DashboardTabBar(tools);
    tools->row()->addWidget(tabs);
    tools->row()->addWidget(new mirante::TabList(tabs, tools));
    const auto button = [tools](QAction *action, const QString &name, icons::Icon icon) {
        auto *result = new QToolButton(tools);
        result->setObjectName(name);
        action->setIcon(icons::icon(icon));
        action->setIconVisibleInMenu(false);
        result->setDefaultAction(action);
        result->setAutoRaise(true);
        result->setIconSize(QSize(18, 18));
        result->setFocusPolicy(Qt::TabFocus);
        tools->row()->addWidget(result);
    };
    buildMenus();
    button(q->findChild<QAction *>(QStringLiteral("newDashboard")),
           QStringLiteral("newDashboardButton"), icons::Icon::Plus);
    tools->row()->addStretch(1);
    tools->row()->addWidget(actions->makeButtons(tools));
    if (appBar) {
        settingsAction->setIcon(icons::icon(icons::Icon::Settings));
        settingsAction->setIconVisibleInMenu(false);
        appBar->addCommand(settingsAction); // shown with the tray, as in the menu
        if (onTopAction)
            appBar->addSwitch(onTopAction);
    }
    button(q->findChild<QAction *>(QStringLiteral("allDashboards")),
           QStringLiteral("dashboardsButton"), icons::Icon::Dashboards);

    auto *central = new QWidget(q);
    auto *column = new QVBoxLayout(central);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    banner = new Banner(central);
    column->addWidget(banner);
    if (data) {
        column->addWidget(new OfferBanner(data->choice(), central));
        column->addWidget(new ForgeBanner(*data, central));
        column->addWidget(new HiddenBanner(*data, central));
    }
    column->addWidget(actions->makeEditBar(central));
    stack = new QStackedWidget(central);
    column->addWidget(stack, 1);

    auto *nothing = new mirante::MessageView(
        icons::icon(icons::Icon::Dashboards), MainWindow::tr("No dashboard is open"),
        MainWindow::tr("Closing a tab keeps its dashboard: open it again from the "
                       "list, or make a new one."));
    nothing->setObjectName(QStringLiteral("nothingOpen"));
    auto *all = new QPushButton(MainWindow::tr("All Dashboards..."));
    connect(all, &QPushButton::clicked, q, &MainWindow::showDashboards);
    nothing->addWidget(all);
    nothingOpen = nothing;
    stack->addWidget(nothingOpen);
    q->setCentralWidget(central);

    pageTabs = new PageTabs(tabs, stack, q);
    connect(pageTabs, &PageTabs::frontWanted, q, &MainWindow::showInFront);
    desktop::whenAppHides(q, [this](bool isHidden) {
        appHidden = isHidden;
        lookIfInSight();
    });

    connect(tabs, &QTabBar::currentChanged, q, [this] { showCurrent(); });
    connect(tabs, &QTabBar::tabMoved, q, [this] {
        store.reorder(tabs->dashboards());
        saveSoon.start();
    });
    connect(tabs, &QTabBar::tabCloseRequested, q, [this](int index) {
        if (const QString page = tabs->pageAt(index); !page.isEmpty())
            pageTabs->close(page);
        else
            askToCloseTab(tabs->dashboardAt(index));
    });
    connect(tabs, &mirante::DashboardTabBar::newRequested, q, &MainWindow::newDashboard);
    connect(tabs, &mirante::DashboardTabBar::newStandardRequested, q,
            &MainWindow::newStandardDashboard);
    connect(tabs, &mirante::DashboardTabBar::listRequested, q, &MainWindow::showDashboards);
    connect(tabs, &mirante::DashboardTabBar::detachRequested, q,
            [this](int index) { q->detach(tabs->dashboardAt(index)); });
    connect(tabs, &mirante::DashboardTabBar::duplicateRequested, q,
            [this](int index) { q->duplicateDashboard(tabs->dashboardAt(index)); });
    connect(tabs, &mirante::DashboardTabBar::detailsRequested, q, [this](int index) {
        mirante::DashboardDialog::edit(store, tabs->dashboardAt(index), q);
    });
    if (data) {
        connect(tabs, &mirante::DashboardTabBar::filterRequested, q, [this](int index) {
            DashboardFilterDialog::edit(store, tabs->dashboardAt(index), *data, q);
        });
    }
    connect(tabs, &mirante::DashboardTabBar::exportRequested, q, [this](int index) {
        dashboardfiles::exportTo(store, layouts(), tabs->dashboardAt(index), q);
    });
}

QAction *MainWindow::Private::action(const QString &text, const QKeySequence &key,
                                     std::function<void()> command)
{
    auto *action = new QAction(text, q);
    action->setShortcut(key);
    connect(action, &QAction::triggered, q, std::move(command));
    return action;
}

void MainWindow::Private::buildMenus()
{
    QMenu *file = q->menuBar()->addMenu(MainWindow::tr("&File"));
    QAction *add = action(MainWindow::tr("New Dashboard"), Qt::CTRL | Qt::SHIFT | Qt::Key_D,
                          [this] { q->newDashboard(); });
    add->setObjectName(QStringLiteral("newDashboard"));
    file->addAction(add);
    file->addSeparator();
    file->addAction(action(MainWindow::tr("Import..."), {}, [this] {
        q->openDashboard(dashboardfiles::importFrom(store, layouts(), q));
    }));
    file->addAction(actions->exportFile());
    file->addSeparator();
    closeTabAction = action(MainWindow::tr("Close Tab"), QKeySequence::Close,
                            [this] { emit tabs->tabCloseRequested(tabs->currentIndex()); });
    closeTabAction->setObjectName(QStringLiteral("closeTab"));
    file->addAction(closeTabAction);
    // Shown by useTray().
    settingsAction = action(MainWindow::tr("Settings..."), Qt::CTRL | Qt::Key_Comma,
                            [this] { q->showSettings(); });
    settingsAction->setObjectName(QStringLiteral("settings"));
    settingsAction->setMenuRole(QAction::PreferencesRole);
    settingsAction->setVisible(false);
    file->addAction(settingsAction);
    quitAction = action(MainWindow::tr("Quit"), QKeySequence::Quit, [] { QApplication::quit(); });
    quitAction->setMenuRole(QAction::QuitRole);
    file->addAction(quitAction);

    actions->fillEditMenu(q->menuBar()->addMenu(MainWindow::tr("&Edit")));

    QMenu *dashboard = q->menuBar()->addMenu(MainWindow::tr("&Dashboard"));
    QAction *addStandard =
        action(MainWindow::tr("New Standard Dashboard"), {}, [this] { q->newStandardDashboard(); });
    addStandard->setObjectName(QStringLiteral("newStandardDashboard"));
    dashboard->addAction(addStandard);
    dashboard->addSeparator();
    actions->fillDashboardMenu(dashboard);
    dashboard->addSeparator();
    dashboard->addAction(actions->details());
    dashboard->addAction(actions->duplicate());
    detachAction =
        action(MainWindow::tr("Detach into Window"), {}, [this] { q->detach(q->current()); });
    dashboard->addAction(detachAction);
    dashboard->addSeparator();
    const auto step = [this](int by) {
        if (tabs->count() > 0)
            tabs->setCurrentIndex((tabs->currentIndex() + by + tabs->count()) % tabs->count());
    };
    nextAction =
        action(MainWindow::tr("Next Tab"), Qt::CTRL | Qt::Key_PageDown, [step] { step(1); });
    previousAction =
        action(MainWindow::tr("Previous Tab"), Qt::CTRL | Qt::Key_PageUp, [step] { step(-1); });
    dashboard->addAction(nextAction);
    dashboard->addAction(previousAction);
    QAction *all = action(MainWindow::tr("All Dashboards..."), Qt::CTRL | Qt::Key_D,
                          [this] { q->showDashboards(); });
    all->setObjectName(QStringLiteral("allDashboards"));
    dashboard->addAction(all);

    QMenu *view = q->menuBar()->addMenu(MainWindow::tr("&View"));
    if (CollectorData *known = data) {
        QAction *pause = action(CollectorCommands::pauseText(known->isPaused()), {},
                                [known] { known->setPaused(!known->isPaused()); });
        pause->setObjectName(QStringLiteral("pauseUpdates"));
        connect(known, &CollectorData::stateChanged, pause, [known, pause] {
            pause->setText(CollectorCommands::pauseText(known->isPaused()));
        });
        view->addAction(pause);
        if (appBar) {
            view->addAction(appBar->foldBranchesAction());
            view->addAction(appBar->foldSummariesAction());
            view->addAction(appBar->hideTitleBarsAction());
            view->addSeparator();
            view->addAction(appBar->accountsAction());
        }
        QAction *looks =
            action(MainWindow::tr("Session Layouts..."), {}, [this] { q->showSessionLayouts(); });
        looks->setObjectName(QStringLiteral("sessionLayouts"));
        view->addAction(looks);
        if (appBar)
            view->addAction(appBar->pillsAction());
        view->addSeparator();
    }
    if (appBar) {
        toolbarAction = action(MainWindow::tr("Toolbar"), {},
                               [this] { showToolbar(toolbarAction->isChecked()); });
        toolbarAction->setObjectName(QStringLiteral("showToolbar"));
        toolbarAction->setCheckable(true);
        toolbarAction->setChecked(true);
        view->addAction(toolbarAction);
        view->addAction(appBar->searchAction());
        view->addSeparator();
    }
    if (desktop::canStayOnTop()) {
        onTopAction = stayOnTopAction(q, mainWindow);
        view->addAction(onTopAction);
    }
    view->addAction(action(MainWindow::tr("Full Screen"), QKeySequence::FullScreen,
                           [this] { q->setWindowState(q->windowState() ^ Qt::WindowFullScreen); }));
    q->menuBar()->addMenu(new CollectorMenu(paths, q));
    addMacWindowMenu(q);

    QMenu *help = q->menuBar()->addMenu(MainWindow::tr("&Help"));
    QAction *updates = action(MainWindow::tr("Check for Updates..."), {},
                              [this] { emit q->checkForUpdatesRequested(); });
    updates->setObjectName(QStringLiteral("checkForUpdates"));
    updates->setMenuRole(QAction::ApplicationSpecificRole); // on macOS below About
    help->addAction(updates);
    QAction *changelog =
        action(MainWindow::tr("Changelog..."), {}, [this] { emit q->changelogRequested(); });
    changelog->setObjectName(QStringLiteral("changelog"));
    help->addAction(changelog);
    aboutAction = action(MainWindow::tr("About High Raven"), {}, [this] { about(); });
    aboutAction->setMenuRole(QAction::AboutRole);
    help->addAction(aboutAction);
}

WindowKeeper *MainWindow::Private::keep(QWidget *window, const QString &name)
{
    return new WindowKeeper(
        window, [this, name](const QString &setup) { return state.place(name, setup); },
        [this, name](const QString &setup, const WindowPlace &place) {
            state.setPlace(name, setup, place);
        });
}

// In the order of the dashboards.
int MainWindow::Private::addTab(const QString &id)
{
    const mirante::Dashboard *dashboard = store.find(id);
    if (!dashboard)
        return -1;
    if (const int index = tabs->indexOf(id); index >= 0)
        return index;
    int index = 0;
    while (index < tabs->count() && tabs->pageAt(index).isEmpty()) {
        const mirante::Dashboard *other = store.find(tabs->dashboardAt(index));
        if (other && other->order > dashboard->order)
            break;
        ++index;
    }
    return tabs->insertDashboard(index, *dashboard);
}

void MainWindow::Private::showToolbar(bool visible)
{
    if (!appBar)
        return;
    state.toolbar = visible;
    toolbarAction->setChecked(visible);
    appBar->setVisible(visible);
    for (const auto &[id, detached] : windows) {
        if (AppToolBar *bar = detached.window->toolBar())
            bar->setVisible(visible);
    }
    saveSoon.start();
}

QAction *MainWindow::Private::stayOnTopAction(QWidget *window, const QString &name)
{
    auto *action =
        new QAction(icons::icon(icons::Icon::Pin), MainWindow::tr("Stay on Top"), window);
    action->setObjectName(QStringLiteral("stayOnTop"));
    action->setIconVisibleInMenu(false);
    action->setCheckable(true);
    action->setChecked(state.onTop.contains(name));
    connect(action, &QAction::triggered, q, [this, name](bool isOn) {
        state.onTop.removeAll(name);
        if (isOn)
            state.onTop << name;
        applyOnTop();
        saveSoon.start();
    });
    return action;
}

// A dialog goes with its window. A window without one, such as the details of a session, goes with
// any that stays on top: it would open under that one.
bool MainWindow::Private::belongsOnTop(const QWidget *window) const
{
    if (window == q)
        return state.onTop.contains(mainWindow);
    for (const auto &[id, detached] : windows) {
        if (window == detached.window)
            return state.onTop.contains(windowOf(id));
    }
    if (const QWidget *parent = window->parentWidget())
        return belongsOnTop(parent->window());
    return (q->isVisible() && state.onTop.contains(mainWindow)) ||
           std::ranges::any_of(windows, [this](const auto &each) {
               return each.second.window->isVisible() && state.onTop.contains(windowOf(each.first));
           });
}

void MainWindow::Private::applyOnTop()
{
    const QWidgetList all = QApplication::topLevelWidgets();
    for (QWidget *window : all) {
        const Qt::WindowType type = window->windowType();
        if (window->isVisible() && (type == Qt::Window || type == Qt::Dialog))
            desktop::setStaysOnTop(window, belongsOnTop(window));
    }
}

// Makes the page of a tab when it is first shown.
void MainWindow::Private::showCurrent()
{
    const QString id = q->current();
    // Editing ends with going to another dashboard. A new one comes already unlocked.
    if (std::exchange(shown, id) != id && !locks.isUnlocked(id))
        locks.lock();
    mirante::DashboardPage *page = nullptr;
    if (!id.isEmpty()) {
        page = pageOf(id);
    }
    QWidget *shownPage = page ? page : pageTabs->page(pageTabs->current());
    stack->setCurrentWidget(shownPage ? shownPage : nothingOpen);
    actions->setPage(page);
    pageTabs->look();
    closeTabAction->setEnabled(shownPage);
    detachAction->setEnabled(page);
    nextAction->setEnabled(tabs->count() > 1);
    previousAction->setEnabled(tabs->count() > 1);
    saveSoon.start();
    if (list)
        list->refresh();
}

mirante::DashboardPage *MainWindow::Private::pageOf(const QString &id)
{
    mirante::DashboardPage *&slot = pages[id];
    if (!slot) {
        slot = new mirante::DashboardPage(services, id);
        windowColor->add(slot);
        stack->addWidget(slot);
    }
    return slot;
}

// The button of a tab is easily hit by accident.
void MainWindow::Private::askToCloseTab(const QString &id)
{
    const mirante::Dashboard *dashboard = store.find(id);
    if (!dashboard || !settings.confirmCloseTab) {
        q->closeTab(id);
        return;
    }
    QMessageBox box(QMessageBox::Question, MainWindow::tr("Close tab"),
                    MainWindow::tr("Close the tab \"%1\"?").arg(dashboard->name),
                    QMessageBox::Cancel, q);
    box.setObjectName(QStringLiteral("confirmCloseTab"));
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(
        MainWindow::tr("Its dashboard is kept. Open it again from All Dashboards."));
    auto *never = new QCheckBox(MainWindow::tr("Do not ask again"));
    box.setCheckBox(never);
    QPushButton *close = box.addButton(MainWindow::tr("Close Tab"), QMessageBox::AcceptRole);
    box.setDefaultButton(close);
    box.exec();
    if (box.clickedButton() != static_cast<QAbstractButton *>(close))
        return;
    if (never->isChecked()) {
        settings.confirmCloseTab = false;
        saveSettings();
    }
    q->closeTab(id);
}

bool MainWindow::Private::saveSettings()
{
    QString error;
    if (settings.save(settingsFile(), &error))
        return true;
    banner->say(MainWindow::tr("The settings could not be saved: %1").arg(error));
    return false;
}

void MainWindow::Private::dropPage(const QString &id)
{
    const auto found = pages.find(id);
    if (found == pages.end())
        return;
    if (actions->page() == found->second)
        actions->setPage(nullptr);
    // Later: the page may be what asked for it.
    stack->removeWidget(found->second);
    found->second->hide();
    found->second->deleteLater();
    pages.erase(found);
}

// Elsewhere Qt adds the program's name to it, which holds the folder of a test copy.
QString MainWindow::Private::detachedTitle(const mirante::Dashboard &dashboard) const
{
    return mirante::macLook() ? paths.titled(dashboard.name) : dashboard.name;
}

void MainWindow::Private::saveState()
{
    saveSoon.stop();
    state.open = tabs->dashboards();
    // The pages do not come back at the next start, so a dashboard is what it starts with.
    state.current = tabs->currentIndex() < 0 ? QString() : pageTabs->lastDashboard();
    if (!detachedPending)
        state.detached = q->detached();
    QString error;
    if (!state.save(&error))
        banner->say(MainWindow::tr("The state of the windows could not be saved: %1").arg(error));
    if (data && settings.groupColors != data->groupColors()) {
        settings.groupColors = data->groupColors();
        saveSettings();
    }
}

// Only this window: a dashboard in a window of its own may be there to stay in sight.
bool MainWindow::Private::hideThis()
{
    if (!q->isVisible() || !canHide())
        return false;
    keeper->save();
    hidPlace = placeOf(q);
    q->hide();
    const QWidgetList all = QApplication::topLevelWidgets();
    if (std::ranges::none_of(all, [](const QWidget *window) { return window->isVisible(); }))
        desktop::setInDock(false);
    return true;
}

void MainWindow::Private::about()
{
    QMessageBox::about(
        q, MainWindow::tr("About High Raven"),
        MainWindow::tr("<b>High Raven</b> %1<p>The AI coding sessions of all your computers.</p>"
                       "<p><a href=\"https://rrgmc.github.io/highraven/\">"
                       "rrgmc.github.io/highraven</a></p>"
                       "<p>Free software under the MIT License. It uses Qt %2 under the GNU Lesser "
                       "General Public License, version 3.</p>")
            .arg(QLatin1String(kVersion), QLatin1String(qVersion())));
}

MainWindow::MainWindow(const AppPaths &paths, const mirante::PanelRegistry &registry,
                       CollectorData *data, QWidget *parent)
    : QMainWindow(parent), d(std::make_unique<Private>(this, paths, registry, data))
{
    setWindowTitle(paths.titled(QStringLiteral("High Raven")));
    resize(1200, 760);
    d->saveSoon.setSingleShot(true);
    d->saveSoon.setInterval(saveDelayMs);
    connect(&d->saveSoon, &QTimer::timeout, this, [this] { d->saveState(); });

    d->buildWindow();
    d->windowColor = new WindowColor(this);
    d->windowColor->add(this);
    d->keeper = d->keep(this, mainWindow);

    connect(&d->store, &mirante::DashboardStore::failed, this,
            [this](const QString &message) { d->banner->say(message); });
    if (data) {
        connect(&data->layouts(), &SessionLayouts::failed, this,
                [this](const QString &message) { d->banner->say(message); });
        data->layouts().setLists([this] { return listlayouts::chosenIn(d->store); });
        connect(data, &CollectorData::commandFailed, this, [this](const QString &message) {
            d->banner->say(tr("The collector did not do that: %1").arg(message));
        });
        new TerminalShower(paths, *data, this);
        connect(data, &CollectorData::terminalAnswered, this,
                [this](const QString & /*session*/, const QString &message) {
                    d->banner->say(message);
                });
    }
    connect(&d->store, &mirante::DashboardStore::detailsChanged, this, [this](const QString &id) {
        const mirante::Dashboard *dashboard = d->store.find(id);
        if (const int index = d->tabs->indexOf(id); index >= 0)
            d->tabs->showDetails(index, *dashboard);
        if (const auto found = d->windows.find(id); found != d->windows.end())
            found->second.window->setWindowTitle(d->detachedTitle(*dashboard));
    });
    connect(&d->store, &mirante::DashboardStore::removed, this, [this](const QString &id) {
        closeTab(id);
        if (const auto found = d->windows.find(id); found != d->windows.end()) {
            DetachedWindow *window = found->second.window;
            d->windows.erase(found);
            window->disconnect(this);
            window->hide();
            window->deleteLater();
        }
        d->state.forget(windowOf(id));
        d->saveSoon.start();
    });

    d->load();
    // Quitting closes the windows one by one, so what was open is written before that.
    qApp->installEventFilter(this);
    // The system ends the session, and may not wait for the rest.
    connect(qApp, &QGuiApplication::commitDataRequest, this, &MainWindow::save,
            Qt::DirectConnection);
}

MainWindow::~MainWindow()
{
    qApp->removeEventFilter(this); // the windows below hide as they go
    if (SessionLayouts *layouts = d->layouts())
        layouts->setLists({});
    // The pages use the store and the editor, and the children of this window outlive both.
    for (const auto &[id, detached] : d->windows)
        delete detached.window;
    for (const auto &[id, page] : d->pages)
        delete page;
    d->store.disconnect(this);
    d->tabs->disconnect(this);
}

void MainWindow::useTray(TrayPlace place, std::unique_ptr<GlobalHotkey> key,
                         std::unique_ptr<GlobalHotkey> nextKey,
                         std::unique_ptr<Autostart> autostart, Notices *notices,
                         const Tray::Timing &timing)
{
    d->autostart = std::move(autostart);
    d->notices = notices;
    AppTray::Commands commands;
    commands.show = [this] { showInFront(); };
    commands.toggle = [this] { toggleApp(); };
    commands.next = [this] { emit nextWanted(); };
    // Later, once the menu of the icon is done: the settings can remove it.
    commands.settings = [this] {
        QMetaObject::invokeMethod(
            this,
            [this] {
                showInFront();
                if (!QApplication::activeModalWidget())
                    showSettings();
            },
            Qt::QueuedConnection);
    };
    // Under a dialog, which may hold something that is not saved, only the dialog comes up.
    commands.quit = [this] {
        if (QApplication::activeModalWidget())
            showInFront();
        else
            QApplication::quit();
    };
    d->tray = std::make_unique<AppTray>(d->paths, windowTitle(), std::move(commands),
                                        std::move(place), std::move(key), std::move(nextKey),
                                        d->autostart.get(), notices, timing);
    connect(d->tray.get(), &AppTray::gaveUp, this, [this] {
        if (!std::exchange(d->pendingStart, false)) {
            // The collector's icon went while this was hidden, and there is no place for its own.
            if (!isVisible())
                showInFront();
            return;
        }
        d->keeper->restore();
        showMinimized();
    });
    d->settings = UiSettings::load(d->settingsFile());
    if (d->data) {
        d->data->setLinkTemplates(d->settings.linkTemplates);
        d->data->setMiddleClickCustom(d->settings.middleClickCustom);
    }
    d->pageTabs->setLimits(d->settings.pages);
    if (d->data && mirante::macLook()) {
        d->dock = new DockCounter(*d->data, this);
        connect(d->dock, &DockCounter::changed, this, &desktop::setDockCounts);
        d->dock->setCounts(d->settings.dock);
    }
    if (const QString problem = d->tray->apply(d->settings, true); !problem.isEmpty())
        d->banner->say(problem);
    d->settingsAction->setVisible(true);
}

void MainWindow::start(bool hidden)
{
    if (hidden && d->tray && d->settings.needsTray() &&
        (d->tray->isShown() || d->tray->isWaiting())) {
        d->pendingStart = true;
        d->detachedPending = !d->state.detached.isEmpty();
        desktop::setInDock(false);
        return;
    }
    d->keeper->restore();
    show();
    const QStringList detachedBefore = d->state.detached;
    for (const QString &id : detachedBefore)
        detach(id);
    // The main window is the one to start with.
    if (!d->windows.empty())
        activateWindow();
}

void MainWindow::showInFront()
{
    d->pendingStart = false;
    if (!isVisible()) {
        d->keeper->restore();
        if (const std::optional<HiddenPlace> place = std::exchange(d->hidPlace, std::nullopt))
            returnToPlace(this, *place);
    }
    // Before the icon comes back to the Dock, which can activate the app.
    desktop::followToCurrentSpace(this);
    desktop::setInDock(true);
    if (std::exchange(d->detachedPending, false)) {
        const QStringList detachedBefore = d->state.detached;
        for (const QString &id : detachedBefore)
            detach(id);
    }
    for (const auto &[id, detached] : d->windows) {
        if (!detached.window->isVisible())
            detached.keeper->restore();
    }
    const QList<Private::Hidden> others = std::exchange(d->hidden, {});
    for (const Private::Hidden &other : others) {
        if (!other.window || other.window->isVisible())
            continue;
        returnToPlace(other.window, other.place);
        desktop::followToCurrentSpace(other.window);
        other.window->show();
        desktop::bringToCurrentDesktop(other.window);
    }
    desktop::showInFront(this);
    if (QWidget *dialog = QApplication::activeModalWidget())
        desktop::showInFront(dialog);
}

void MainWindow::hideApp()
{
    if (!d->canHide()) {
        showMinimized();
        return;
    }
    save();
    const QWidgetList windows = QApplication::topLevelWidgets();
    for (QWidget *window : windows) {
        const Qt::WindowType type = window->windowType();
        if (window == this || !window->isVisible() || (type != Qt::Window && type != Qt::Dialog))
            continue;
        d->hidden << Private::Hidden{window, placeOf(window)};
        window->hide();
    }
    d->hidPlace = placeOf(this);
    hide();
    desktop::setInDock(false);
}

void MainWindow::toggleApp()
{
    // A dialog that waits for an answer never hides.
    if (isVisible() && !isMinimized() && desktop::isInFront() && !QApplication::activeModalWidget())
        hideApp();
    else
        showInFront();
}

void MainWindow::save()
{
    if (!d->pendingStart)
        d->keeper->save();
    for (const auto &[id, detached] : d->windows)
        detached.keeper->save();
    d->saveState();
    d->store.flush();
}

mirante::DashboardStore &MainWindow::store() const
{
    return d->store;
}

mirante::LockState &MainWindow::locks() const
{
    return d->locks;
}

mirante::DashboardDisplay &MainWindow::display() const
{
    return d->display;
}

QList<QAction *> MainWindow::appActions() const
{
    return {d->quitAction, d->aboutAction};
}

void MainWindow::newDashboard()
{
    mirante::Dashboard dashboard;
    dashboard.name = d->store.freeName(tr("New dashboard"));
    const QString id = d->store.add(dashboard);
    d->locks.setUnlocked(id, true); // it is empty: the next thing to do is to fill it
    openDashboard(id);
}

void MainWindow::newStandardDashboard()
{
    mirante::Dashboard dashboard = standardDashboard(d->registry, d->editor);
    dashboard.name = d->store.freeName(dashboard.name);
    openDashboard(d->store.add(dashboard));
}

void MainWindow::duplicateDashboard(const QString &id)
{
    openDashboard(d->store.duplicate(id));
}

void MainWindow::openDashboard(const QString &id)
{
    if (const auto found = d->windows.find(id); found != d->windows.end()) {
        desktop::showInFront(found->second.window);
        return;
    }
    const int index = d->addTab(id);
    if (index < 0)
        return;
    d->tabs->setCurrentIndex(index);
    d->showCurrent();
}

void MainWindow::closeTab(const QString &id)
{
    const int index = d->tabs->indexOf(id);
    if (index < 0)
        return;
    d->locks.setUnlocked(id, false);
    d->dropPage(id);
    d->tabs->removeTab(index); // shows another one
    if (d->tabs->count() == 0)
        d->showCurrent();
}

bool MainWindow::selectSession(const QString &session)
{
    const auto selectInWindow = [&](DetachedWindow *window) {
        mirante::DashboardPage *page = window->page();
        if (!page || !page->hasItem(session))
            return false;
        if (!window->isVisible())
            showInFront(); // it hid with this one, and comes back with it
        desktop::showInFront(window);
        page->showItem(session);
        return true;
    };
    // A click in a dashboard with a window of its own stays there when it can.
    auto *active = qobject_cast<DetachedWindow *>(QApplication::activeWindow());
    if (active && selectInWindow(active))
        return true;
    if (const QString id = current(); !id.isEmpty() && d->pageOf(id)->hasItem(session)) {
        showInFront();
        d->pageOf(id)->showItem(session);
        return true;
    }
    return std::ranges::any_of(
        d->windows, [&](const auto &entry) { return selectInWindow(entry.second.window); });
}

void MainWindow::detach(const QString &id)
{
    const mirante::Dashboard *dashboard = d->store.find(id);
    if (!dashboard || d->windows.contains(id))
        return;
    // The page goes with its panels, if it was shown before.
    mirante::DashboardPage *page = nullptr;
    if (const auto found = d->pages.find(id); found != d->pages.end()) {
        page = found->second;
        d->pages.erase(found);
        if (d->actions->page() == page)
            d->actions->setPage(nullptr);
        d->stack->removeWidget(page);
    } else {
        page = new mirante::DashboardPage(d->services, id);
    }
    auto *window = new DetachedWindow(d->services, d->data, page, d->quitAction, d->aboutAction);
    window->setWindowTitle(d->detachedTitle(*dashboard));
    if (AppToolBar *bar = window->toolBar()) {
        bar->setVisible(d->state.toolbar);
        connect(bar, &AppToolBar::showRequested, this, [this] { d->showToolbar(true); });
    }
    if (desktop::canStayOnTop())
        window->addStayOnTop(d->stayOnTopAction(window, windowOf(id)));
    d->windowColor->add(window);
    Private::Detached &detached = d->windows[id];
    detached = {window, d->keep(window, windowOf(id))};
    connect(window, &DetachedWindow::duplicateRequested, this, [this](const QString &original) {
        duplicateDashboard(original);
        desktop::showInFront(this); // the copy is a tab here
    });
    connect(window, &DetachedWindow::closed, this, [this](const QString &closed) {
        if (!d->ending)
            putBack(closed);
    });

    if (const int index = d->tabs->indexOf(id); index >= 0)
        d->tabs->removeTab(index);
    d->showCurrent();
    detached.keeper->restore();
    window->show();
}

void MainWindow::putBack(const QString &id)
{
    const auto found = d->windows.find(id);
    if (found == d->windows.end())
        return;
    const Private::Detached detached = found->second;
    detached.keeper->save(); // the place for the next time
    mirante::DashboardPage *page = detached.window->takePage();
    d->windows.erase(found);
    d->pages[id] = page;
    d->stack->addWidget(page);
    detached.window->hide();
    detached.window->deleteLater();
    openDashboard(id);
}

void MainWindow::showDashboards()
{
    if (d->list)
        return;
    DashboardsDialog dialog(
        d->store, d->layouts(),
        [this](const QString &id) { return d->tabs->indexOf(id) >= 0 || d->windows.contains(id); },
        this);
    d->list = &dialog;
    connect(&dialog, &DashboardsDialog::openRequested, this, [this, &dialog](const QString &id) {
        dialog.accept();
        openDashboard(id);
    });
    dialog.exec();
    d->list = nullptr;
}

void MainWindow::showSessionLayouts()
{
    if (SessionLayouts *layouts = d->layouts())
        SessionLayoutsDialog::edit(*layouts, d->data->looks(), layouts->set().standard().id, this);
}

void MainWindow::showSettings()
{
    if (!d->tray)
        return;
    const std::optional<bool> wasAtSignIn =
        d->autostart ? std::optional<bool>(d->autostart->state() == Autostart::State::On)
                     : std::nullopt;
    SettingsDialog dialog(
        d->settings,
        {.startAtSignIn = wasAtSignIn,
         .hasTray = d->tray->isPossible(),
         .notices = d->notices,
         .data = d->data,
         .hasDock = d->dock != nullptr,
         .openNoticeRules =
             [this] {
                 return CollectorMenu::openSettings(d->paths, QStringLiteral("notifications"),
                                                    this);
             }},
        [this, wasAtSignIn](const UiSettings &settings, bool startAtSignIn) {
            if (const QString problem = d->tray->apply(settings); !problem.isEmpty())
                return problem;
            if (d->autostart && wasAtSignIn && *wasAtSignIn != startAtSignIn) {
                QString error;
                if (!d->autostart->setOn(startAtSignIn, &error)) {
                    d->tray->apply(d->settings, true);
                    return error.isEmpty() ? tr("Starting at sign-in could not be changed.")
                                           : error;
                }
            }
            d->settings = settings;
            d->pageTabs->setLimits(settings.pages);
            busymotion::setWanted(settings.animatesWork);
            d->windowColor->setColor(settings.windowColor);
            if (d->data) // the lists set them
                d->settings.groupColors = d->data->groupColors();
            if (d->data) {
                d->data->setLinkTemplates(settings.linkTemplates);
                d->data->setMiddleClickCustom(settings.middleClickCustom);
            }
            if (d->dock)
                d->dock->setCounts(settings.dock);
            QString error;
            return d->settings.save(d->settingsFile(), &error)
                       ? QString()
                       : tr("The settings could not be saved: %1").arg(error);
        },
        this);
    dialog.exec();
}

PageTabs &MainWindow::pageTabs() const
{
    return *d->pageTabs;
}

bool MainWindow::checksForUpdates() const
{
    return d->settings.checkForUpdates;
}

QString MainWindow::current() const
{
    return d->tabs->dashboardAt(d->tabs->currentIndex());
}

QStringList MainWindow::openTabs() const
{
    return d->tabs->dashboards();
}

QStringList MainWindow::detached() const
{
    QStringList ids;
    for (const auto &[id, window] : d->windows)
        ids << id;
    return ids;
}

void MainWindow::Private::lookIfInSight()
{
    pageTabs->setInSight(q->isVisible() && !q->isMinimized() && !appHidden);
}

void MainWindow::showEvent(QShowEvent *event)
{
    QMainWindow::showEvent(event);
    d->lookIfInSight();
}

void MainWindow::hideEvent(QHideEvent *event)
{
    QMainWindow::hideEvent(event);
    d->lookIfInSight();
}

// Qt makes the system's window anew for the first web page (docs/platforms.md, "Qt WebEngine"),
// without what was set on the old one.
void MainWindow::Private::renewWindow()
{
    desktop::renew(q);
    if (!mirante::macLook())
        return;
    // Qt tells the system that the toolbars are one area with the title bar when that changes, and
    // which part of it a toolbar has when it shows.
    q->setUnifiedTitleAndToolBarOnMac(false);
    q->setUnifiedTitleAndToolBarOnMac(true);
    const auto bars = q->findChildren<QToolBar *>(Qt::FindDirectChildrenOnly);
    for (QToolBar *bar : bars) {
        if (!bar->isHidden()) {
            bar->hide();
            bar->show();
        }
    }
}

bool MainWindow::event(QEvent *event)
{
    if (event->type() == QEvent::WinIdChange && internalWinId()) {
        const WId before = std::exchange(d->systemWindow, internalWinId());
        if (before && before != d->systemWindow) // later, once it is shown
            QTimer::singleShot(0, this, [this] { d->renewWindow(); });
    }
    return QMainWindow::event(event);
}

void MainWindow::changeEvent(QEvent *event)
{
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange)
        d->lookIfInSight();
    if (event->type() != QEvent::WindowStateChange || !isMinimized() ||
        !d->settings.minimizeToTray || desktop::tellsBeforeMinimizing())
        return;
    // Later: the system is still minimizing it.
    QTimer::singleShot(0, this, [this] {
        if (isMinimized())
            d->hideThis();
    });
}

// Windows: hides instead of being minimized. A dialog that waits for an answer never hides, so its
// window does not leave it alone.
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
    if (desktop::asksToMinimize(eventType, message) && d->settings.minimizeToTray &&
        !isMinimized() && !QApplication::activeModalWidget() && d->hideThis()) {
        *result = 0;
        return true;
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}

// The main window is the program: closing it closes the detached ones too, and they come back with
// it at the next start. Unless the user wants it to stay in the tray.
void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!d->ending && d->settings.closeToTray && d->canHide()) {
        event->ignore();
        hideApp();
        return;
    }
    const bool isFirst = !std::exchange(d->ending, true);
    if (isFirst)
        save();
    for (const auto &[id, detached] : d->windows)
        detached.window->close();
    event->accept();
    // With the icon, the last window does not end the program by itself.
    if (isFirst && !QApplication::quitOnLastWindowClosed())
        QMetaObject::invokeMethod(qApp, &QApplication::quit, Qt::QueuedConnection);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::Quit && watched == qApp && !d->ending) {
        save();
        d->ending = true;
    }
    // Any window that comes or goes: it, or the ones without a window of their own, may change.
    if ((event->type() == QEvent::Show || event->type() == QEvent::Hide) && !event->spontaneous() &&
        !d->state.onTop.isEmpty() && watched->isWidgetType() &&
        static_cast<QWidget *>(watched)->isWindow())
        d->applyOnTop();
    return QMainWindow::eventFilter(watched, event);
}

} // namespace highraven
