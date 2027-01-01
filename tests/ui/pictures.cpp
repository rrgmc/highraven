// Draws the windows to picture files, to look at them without taking the screen or the keyboard.
// Not a test: build the target highraven_pictures and run it with a folder for the pictures. It
// uses the real platform, whose fonts and style the offscreen one does not have, but shows nothing.
// After the folder come the parts to draw, such as "layouts", or none for all of them.
#include "../collector/FakeForges.h"
#include "../collector/TestServer.h"
#include "../notices/FakeNotifier.h"
#include "RealPanels.h"
#include "collector/Collector.h"
#include "collector/Machines.h"
#include "collector/PairingDesk.h"
#include "dialogs/CategoriesDialog.h"
#include "dialogs/CollectorsDialog.h"
#include "dialogs/ConnectDialog.h"
#include "dialogs/ForgeTokenDialog.h"
#include "dialogs/ForgeTokensDialog.h"
#include "dialogs/MachinesDialog.h"
#include "dialogs/PairMachineDialog.h"
#include "dialogs/SettingsPage.h"
#include "mirante/dashboard/DashboardDialog.h"
#include "mirante/dashboard/DashboardDisplay.h"
#include "mirante/dashboard/DashboardPage.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/PanelTypeList.h"
#include "mirante/dashboard/layout/CellFrame.h"
#include "mirante/dashboard/layout/DragMime.h"
#include "mirante/dashboard/layout/LayoutView.h"
#include "mirante/dashboard/layout/LockState.h"
#include "mirante/dashboard/layout/Presets.h"
#include "mirante/dashboard/panels/PanelRegistry.h"
#include "mirante/look/AppStyle.h"
#include "mirante/look/FrameColor.h"
#include "notices/Notices.h"
#include "paired/CollectorPairer.h"
#include "paired/CollectorWatch.h"
#include "paired/PairedList.h"
#include "platform/core/PrivateFiles.h"
#include "platform/core/PrivateWrite.h"
#include "platform/gui/AppPicture.h"
#include "platform/gui/GuiApplication.h"
#include "protocol/Event.h"
#include "protocol/ProtocolVersion.h"
#include "samples/SampleSessions.h"
#include "secure/PairingLink.h"
#include "secure/PinnedClient.h"
#include "secure/Tls.h"
#include "support/AskCollector.h"
#include "support/FakeCodex.h"
#include "tray/AgentsDialog.h"
#include "tray/OwnCollector.h"
#include "tray/Tray.h"
#include "tray/TrayPicture.h"
#include "tray/WatcherSettingsDialog.h"
#include "ui/AppLinksPage.h"
#include "ui/CollectorButton.h"
#include "ui/MainWindow.h"
#include "ui/NotificationsButton.h"
#include "ui/ReleaseNotesView.h"
#include "ui/SettingsDialog.h"
#include "ui/UpdateNotifier.h"
#include "ui/WindowColor.h"
#include "ui/dashboard/DashboardFilterDialog.h"
#include "ui/dashboard/DashboardsDialog.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/data/Texts.h"
#include "ui/panels/SessionDetailsPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/rows/FieldPills.h"
#include "ui/rows/FilterIcons.h"
#include "ui/rows/NoticePicture.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/RowListView.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionParts.h"
#include "ui/sessions/AccountsDialog.h"
#include "ui/sessions/AttentionNoteDialog.h"
#include "ui/sessions/ComputersSettingsDialog.h"
#include "ui/sessions/IconPicker.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/PillsDialog.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionLayoutDialog.h"
#include "ui/sessions/SessionLayoutsDialog.h"
#include "ui/sessions/UsageSettingsDialog.h"
#include "watcher/ClaudeHooks.h"
#include "watcher/Watcher.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyleHints>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimeZone>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <source_location>
#include <utility>

using namespace highraven;

namespace
{

// Keeps every window off the screen, and the user's key presses out of them: a window that is out
// of sight can still have the keyboard, and a key that opens a menu there would wait for ever.
class OffScreen : public QObject
{
protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Polish:
            if (auto *widget = qobject_cast<QWidget *>(watched); widget && widget->isWindow())
                widget->setAttribute(Qt::WA_DontShowOnScreen);
            return false;
        case QEvent::ShortcutOverride: // accepted, so that Qt looks for no shortcut either
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            // The system's come to the QWindow first. QTest::keyClicks gives its own to the widget,
            // and marks them as spontaneous too.
            if (!watched->isWindowType())
                return false;
            event->accept();
            return true;
        case QEvent::InputMethod: // a composed letter, which goes straight to the widget
            return true;
        default:
            return false;
        }
    }
};

void settle()
{
    for (int i = 0; i < 5; ++i)
        QCoreApplication::processEvents();
}

// The icons of the programs in every state, on a taskbar of this theme: in color, then as macOS
// shows them, each at 16 and 32 pixels and large.
void drawTrayIcons(const QString &file, bool dark)
{
    using Health = TrayView::Health;
    constexpr int kCell = 190;
    constexpr int kRow = 144;
    QImage sheet(4 * kCell, 6 * kRow, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    QPainter painter(&sheet);
    int row = 0;
    for (const bool oneColor : {false, true}) {
        for (const App app : {App::Ui, App::Watcher, App::Collector}) {
            int column = 0;
            for (const Health health :
                 {Health::Good, Health::Starting, Health::Waiting, Health::Trouble}) {
                int x = column * kCell + 8;
                for (const int size : {16, 32, 96}) {
                    QImage icon =
                        trayPicture(app, health, oneColor).pixmap(QSize(size, size), 1.0).toImage();
                    if (size == 96) { // larger than any that the icon holds
                        icon = QImage(size, size, QImage::Format_ARGB32_Premultiplied);
                        icon.fill(Qt::transparent);
                        QPainter large(&icon);
                        paintTrayPicture(large, size, app, health, oneColor);
                    }
                    if (oneColor && dark)
                        icon.invertPixels(QImage::InvertRgb);
                    painter.drawImage(x, row * kRow + 24, icon);
                    x += size + 12;
                }
                ++column;
            }
            ++row;
        }
    }
    painter.end();
    if (!sheet.save(file))
        qWarning("cannot write %s", qPrintable(file));
}

// The app icons at the sizes of their files, on a taskbar of this theme.
void drawAppIcons(const QString &file, bool dark)
{
    QImage sheet(720, 2 * 280, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    QPainter painter(&sheet);
    int y = 12;
    for (const App app : {App::Ui, App::Watcher}) {
        int x = 12;
        for (const int size : {16, 20, 24, 32, 40, 48, 64, 128, 256}) {
            painter.drawImage(x, y, appPicture(app, size));
            x += size + 8;
        }
        y += 280;
    }
    painter.end();
    if (!sheet.save(file))
        qWarning("cannot write %s", qPrintable(file));
}

// The square pictures of the notifications on macOS and Windows: large, and as small as they show
// there.
void drawNoticePictures(const QString &file)
{
    PillLooks looks;
    looks.set(QStringLiteral("project"), QStringLiteral("example/bird"),
              {QStringLiteral("lucide:bird"), PillLook::Shows::Name, {}});
    looks.set(QStringLiteral("project"), QStringLiteral("example/claude"),
              {QStringLiteral("brand:claude"), PillLook::Shows::Name, {}});
    const std::vector<std::pair<const char *, const char *>> samples{
        {"needs_input", "example/bird"},       {"may_need_input", "example/bird"},
        {"stuck", "example/claude"},           {"error", "example/shop"},
        {"ci_failed", "example/web-shop"},     {"pr_blocked", "example/data-loader"},
        {"ready_to_merge", "example/website"}, {"turn_finished", "example/tools"},
        {"pr_merged", "example/phone-app"},    {"all_merged", "example/notes"},
        {"tag_passed", "example/shop"},        {"pushed", "example/notes"},
        {"not_landed", "example/music"},       {"main_away", ""},
        {"approval", "example/bird"}, // of needs_input, with its reason
    };
    constexpr int cell = 150;
    constexpr int columns = 7;
    QImage sheet(columns * cell, 4 * cell, QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&sheet);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (const bool dark : {false, true}) {
        const int top = dark ? 2 * cell : 0;
        painter.fillRect(0, top, sheet.width(), 2 * cell, QColor(dark ? 0x3a3a3a : 0xe4e4e4));
        for (int i = 0; i < int(samples.size()); ++i) {
            Notice notice;
            notice.kind = QLatin1String(samples[size_t(i)].first);
            if (notice.kind == QLatin1String(kReasonApproval)) {
                notice.reason = notice.kind;
                notice.kind = QStringLiteral("needs_input");
            }
            notice.project = QLatin1String(samples[size_t(i)].second);
            const QImage picture = NoticePicture::draw(notice, looks);
            const QPoint at(i % columns * cell + 10, top + i / columns * cell + 10);
            const auto draw = [&](const QPoint &place, int side) {
                painter.drawImage(place, picture.scaled(side, side, Qt::KeepAspectRatio,
                                                        Qt::SmoothTransformation));
            };
            draw(at, 80);
            draw(at + QPoint(90, 40), 40);
        }
    }
    painter.end();
    if (!sheet.save(file))
        qWarning("cannot write %s", qPrintable(file));
}

// The user has looked at some of the sample sessions since their news, so that titles
// with the badge "New" and without are side by side.
void lookAtSome(Board &board)
{
    for (const auto *id :
         {"claude:prices", "claude:search", "claude:backup", "claude:old", "codex:import"})
        board.handleNoticesOf(QLatin1String(id));
}

// macOS gives scroll bars a lane of their own while a mouse is connected. The pictures show them
// over the content, as without a mouse, so that they look the same on every Mac.
class PictureStyle : public mirante::AppStyle
{
public:
    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
#ifdef Q_OS_MACOS
        if (hint == SH_ScrollBar_Transient)
            return 1;
#endif
        return mirante::AppStyle::styleHint(hint, option, widget, returnData);
    }
};

struct Pictures {
    QDir folder;
    QString theme;

    void take(QWidget &widget, const QString &name) const
    {
        settle();
        const QString file = folder.filePath(theme + '-' + name + ".png");
        // On macOS a window with a toolbar is see-through, and the system draws what is behind it.
        const QPixmap drawn = widget.grab();
        QPixmap picture(drawn.size());
        picture.setDevicePixelRatio(drawn.devicePixelRatio());
        picture.fill(widget.palette().color(QPalette::Window));
        QPainter(&picture).drawPixmap(0, 0, drawn);
        if (!picture.save(file))
            qWarning("cannot write %s", qPrintable(file));
    }

    void trays() const
    {
        drawAppIcons(folder.filePath(theme + "-app-icons.png"), theme == "dark");
        drawNoticePictures(folder.filePath("notice-pictures.png"));
        drawTrayIcons(folder.filePath(theme + "-tray-icons.png"), theme == "dark");
        Tray::Program program;
        program.app = App::Watcher;
        program.name = "High Raven Collector";
        program.version = "1.2.3";
        program.look = [] {
            return TrayView{.health = TrayView::Health::Waiting,
                            .lines = {"home: connected", "laptop: not reached, 12 events wait"}};
        };
        program.openUi = [] {};
        program.commands = {{.text = "&Connect to a Collector...", .run = [] {}},
                            {.text = "&Settings...", .run = [] {}}};
        program.switches = {{.text = "&Pause tracking", .state = [] { return false; }, .set = {}}};
        program.stopText = "Qu&it Collector";
        program.stop = [] {};
        // No place for an icon: only the menu is drawn.
        TrayPlace none;
        none.isAvailable = [] { return false; };
        Tray tray(program, none, Tray::Timing());
        take(tray.menu(), "tray-menu");

        // The one app, with the collector of this computer (docs/one-app.md).
        program.look = [] {
            return TrayView{
                .health = TrayView::Health::Good,
                .lines = {
                    "home: connected",
                    "Sessions kept on this computer: running, 2 other computers report to it"}};
        };
        program.commands = {{.text = "&Connect to a Collector...", .run = [] {}},
                            {.text = "&Pair a Machine...", .run = [] {}},
                            {.text = "&Settings...", .run = [] {}}};
        program.stopText = "Qu&it Collector";
        Tray app(program, none, Tray::Timing());
        take(app.menu(), "tray-menu-app");
        program.look = [] {
            return TrayView{.health = TrayView::Health::Good,
                            .lines = {"home: connected", "laptop: connected",
                                      "Stands in for home when it cannot be reached"}};
        };
        Tray standby(program, none, Tray::Timing());
        take(standby.menu(), "tray-menu-secondary");
        program.look = [] {
            return TrayView{
                .health = TrayView::Health::Trouble,
                .lines = {
                    "home: not reached, 3 events wait",
                    "Keeping the sessions on this computer stopped, and starts again in 1 min",
                    "config.json: \"port\" is not a port"}};
        };
        program.commands = {{.text = "&Connect to a Collector...", .run = [] {}},
                            {.text = "&Settings...", .run = [] {}}};
        Tray waiting(program, none, Tray::Timing());
        take(waiting.menu(), "tray-menu-app-waiting");
    }

    void all() const
    {
        trays();
        const QTemporaryDir data;
        testing::RealPanels panels;
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        window.start();
        mirante::DashboardStore &store = window.store();
        const QString first = window.current();
        take(window, "first-start");
        {
            CollectorWatch watch(AppPaths(data.path()), TokenKind::Ui);
            testing::Shown shown;
            Notices notices(AppPaths(data.path()), watch,
                            std::make_unique<testing::FakeNotifier>(shown), {}, Notices::Options());
            SettingsDialog settings(
                {.closeToTray = true, .globalKey = QKeySequence("Alt+Shift+H")},
                {.startAtSignIn = true,
                 .notices = &notices,
                 .data = &panels.data,
                 .hasDock = true,
                 .openNoticeRules = [] { return true; }},
                [](const UiSettings &, bool) { return QString(); }, &window);
            settings.show();
            take(settings, "settings");
            settings.showPage("notifications");
            take(settings, "settings-notifications");
            settings.showField(settings.findChild<QWidget *>("whichMachines"));
            settings.findChild<QComboBox *>("whichMachines")->setCurrentIndex(1);
            take(settings, "settings-notifications-more");
            settings.findChild<QComboBox *>("whichMachines")->setCurrentIndex(0);
            settings.showPage("appearance");
            take(settings, "settings-appearance");
            settings.showPage("opening");
            auto *links = settings.findChild<AppLinksPage *>();
            links->showAccounts(
                {{"0a1b", "claude", "Work", {{"laptop", "~/.claude-work"}, {"desk", "~/.claude"}}},
                 {"2c3d", "claude", "Personal", {{"laptop", "Claude Desktop"}}},
                 {"4e5f", "codex", "", {{"laptop", "~/.codex"}}}});
            auto *address = links->findChild<QLineEdit *>("linkTemplate");
            address->selectAll();
            address->insert("switcher://open/work/{link}");
            take(settings, "settings-opening");
            address->selectAll();
            address->insert("switcher://open/work");
            settings.okButton()->click();
            take(settings, "settings-opening-problem");
        }
        {
            const QString manifest = data.filePath("update.json");
            QFile file(manifest);
            if (!file.open(QIODevice::WriteOnly))
                qFatal("No manifest");
            file.write(R"({"schema": 1, "version": "999.1.0", "url": "https://example.com/r",
                "notes": "### Added\n\n- A list can show the machine first.\n- **File > Settings…** has more.",
                "assets": {"macos": {"url": "https://example.com/a.pkg"}}})");
            file.close();
            UpdateNotifier updates({.file = data.filePath("updates.json"),
                                    .isOn = [] { return true; },
                                    .manifest = QUrl::fromLocalFile(manifest),
                                    .changelog = QUrl::fromLocalFile(HIGHRAVEN_CHANGELOG),
                                    .platform = shared::update_check::Platform{"macos", "aarch64"}},
                                   &window);
            updates.checkNow();
            QDialog *notice = nullptr;
            while (!(notice = window.findChild<QDialog *>("updateNotice")))
                QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
            take(*notice, "update");
            updates.showChangelog();
            auto *history = window.findChild<QDialog *>("changelogDialog");
            while (history->findChild<ReleaseNotesView *>()->text().isEmpty())
                QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents);
            take(*history, "changelog");
            history->close();
            notice->close();
        }

        store.setDetails(first, "Work", "#3b82f6");
        window.newDashboard();
        take(window, "empty-editing");
        window.locks().setUnlocked(window.current(), false);
        take(window, "empty-locked");
        store.setDetails(window.current(), "Home projects", "#22c55e");
        const QString second = window.current();
        window.openDashboard(first);

        window.locks().setUnlocked(first, true);
        take(window, "editing");
        drag(window, 0.5, 0.5, "drop-center");
        drag(window, 0.95, 0.5, "drop-edge");
        drag(window, 0.5, 0.5, "drop-replace", Qt::ControlModifier);
        window.findChild<QToolButton *>("addPanelButton")->click();
        if (auto *popup = window.findChild<QWidget *>("panelTypePopup")) {
            take(*popup, "add-panel");
            popup->close();
        }
        window.display().setHidesTitleBars(true);
        take(window, "editing-title-bars");
        window.display().setShowsHiddenTitleBars(false);
        take(window, "editing-title-bars-hidden");
        window.display().setShowsHiddenTitleBars(true);
        window.display().setHidesTitleBars(false);
        window.locks().setUnlocked(first, false);

        page(window)->toggleMaximized(page(window)->view()->cellAt({0}));
        take(window, "maximized");
        page(window)->toggleMaximized();

        mirante::Dashboard many;
        many.name = "Future";
        many.color = "#ec4899";
        many.layout = mirante::presets::build(3, *store.layout(first));
        for (mirante::LayoutNode &row : many.layout.children)
            row.panel = {};
        mirante::LayoutNode unknown;
        unknown.panel = mirante::Panel{mirante::newId(), "graph", "Build times", {}, {}};
        many.layout = unknown;
        window.openDashboard(store.add(many));
        take(window, "unknown-panel");
        window.openDashboard(first);

        window.resize(window.minimumSizeHint().width(), 420);
        take(window, "narrow");
        window.locks().setUnlocked(first, true);
        window.resize(window.minimumSizeHint().width(), 420);
        take(window, "narrow-editing");
        window.locks().setUnlocked(first, false);
        // More tabs than fit, with the button that lists them.
        QStringList more;
        for (int i = 1; i <= 8; ++i) {
            mirante::Dashboard one;
            one.name = QStringLiteral("Dashboard %1").arg(i);
            more << store.add(one);
            window.openDashboard(more.last());
        }
        window.openDashboard(first);
        window.resize(700, 420);
        take(window, "many-tabs");
        for (const QString &id : more)
            window.closeTab(id);
        window.resize(1200, 760);

        window.detach(second);
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (qobject_cast<DetachedWindow *>(widget))
                take(*widget, "detached");
        }
        window.putBack(second);

        DashboardsDialog dialog(
            store, &panels.data.layouts(), [&](const QString &id) { return id != second; },
            &window);
        dialog.show();
        take(dialog, "all-dashboards");
        dialog.hide();
        mirante::DashboardDialog details("Work", "#3b82f6", &window);
        details.show();
        take(details, "details");
        details.hide();

        for (const QString &id : window.openTabs())
            window.closeTab(id);
        take(window, "nothing-open");
        window.close();
    }

    // The colors of the settings, on the main window and a detached one.
    void windowColors() const
    {
        const QTemporaryDir data;
        testing::RealPanels panels;
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        window.start();
        const QString first = window.current();
        window.newDashboard();
        window.detach(window.current());
        window.newDashboard();
        window.openDashboard(first);
        DetachedWindow *detached = nullptr;
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *found = qobject_cast<DetachedWindow *>(widget))
                detached = found;
        }
        window.findChild<QAction *>("toolbarFoldBranches")->trigger();
        for (const QString &color : {QStringLiteral("#fae59a"), QStringLiteral("#d0e2f7"),
                                     QStringLiteral("#2c3b57"), QStringLiteral("#4a3551")}) {
            WindowColor painter;
            painter.add(&window);
            painter.add(detached);
            painter.setColor(QColor(color));
            take(window, "window-color-" + color.mid(1));
            take(*detached, "window-color-detached-" + color.mid(1));
        }
    }

    // Every panel in the window's color, then in a dark one of its own.
    void panelBackgrounds(MainWindow &window) const
    {
        const mirante::LayoutNode before = *window.store().layout(window.current());
        const auto setAll = [&](const QString &background) {
            mirante::LayoutNode layout = before;
            mirante::layout::forEachPanel(
                layout, [&](mirante::Panel &panel) { panel.background = background; });
            window.store().setLayout(window.current(), layout);
        };
        WindowColor painter;
        painter.add(&window);
        setAll(mirante::framecolor::kOfWindow);
        take(window, "panel-background-window-uncolored");
        painter.setColor(QColor("#d0e2f7"));
        take(window, "panel-background-window");
        painter.setColor({});
        setAll(QStringLiteral("#2c3b57"));
        take(window, "panel-background-dark");
        window.store().setLayout(window.current(), before);
    }

    // The panels and the details window, over a collector with invented sessions.
    void sessions() const
    {
        testing::TestServer server(LiveStream::Timing(), QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        server.board->addCategory("Client work", "#3b82f6");
        server.board->addCategory("Side projects", "#22c55e");
        server.board->setProjectCategory("example/shop", 1);
        server.board->apply(samples::events(now));
        for (const QString &account : samples::kAccounts)
            server.board->setAccountName(account, account);
        server.board->setSessionCategory("claude:site", 2);
        server.board->tick();
        lookAtSome(*server.board);

        const QTemporaryDir data;
        testing::RealPanels panels(server.place(), testing::kToken,
                                   testing::TestServer::identity().fingerprint());
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        panels.data.start();
        window.start();
        {
            // The activity feed beside the sessions, and no details panel: only without one does
            // the list show the details beside it.
            mirante::LayoutNode layout = *window.store().layout(window.current());
            mirante::LayoutNode &tabs = layout.children[1];
            tabs.children.erase(tabs.children.begin());
            tabs.titles.erase(tabs.titles.begin());
            window.store().setLayout(window.current(), layout);
        }
        wait([&] { return panels.data.isLive(); });
        // Only the UI knows these: whatever loads the sessions again takes them away.
        const auto addForges = [&panels] {
            for (const SessionPointer &known : panels.data.sessions().values()) {
                Session session = samples::withForge(known->session, currentTime());
                // Its details have the button that opens it, with a menu where the app is
                // installed.
                if (session.id == "claude:release") {
                    session.open.web = "https://claude.ai/code/session_01AB";
                    session.open.app = "claude://claude.ai/code/session_01AB";
                }
                panels.data.put(session);
            }
        };
        addForges();
        auto *list = window.findChild<RowListView *>("sessionList");
        wait([&] { return list->model()->rowCount() > 10; });
        wait([&] {
            auto *feed = window.findChild<RowListView *>("activityList");
            return feed && feed->model()->rowCount() > 10;
        });
        take(window, "sessions");
        {
            // The sessions in a tab that shows how many there are, in front and behind another.
            const mirante::LayoutNode before = *window.store().layout(window.current());
            mirante::LayoutNode layout = before;
            mirante::LayoutNode &tabs = layout.children[1];
            tabs.children.insert(tabs.children.begin(), layout.children[0]);
            tabs.titles.insert(tabs.titles.begin(), "Favorites");
            tabs.counted.assign(tabs.children.size(), false);
            tabs.counted[0] = true;
            tabs.current = 0;
            window.store().setLayout(window.current(), tabs);
            take(window, "tab-count");
            window.store().setLayout(window.current(), mirante::layout::setCurrentTab(tabs, {}, 1));
            take(window, "tab-count-behind");
            window.store().setLayout(window.current(), before);
        }
        panelBackgrounds(window);
        columns(window, panels);
        groupTabs(window, panels);
        colorsAndDetails(window, panels);
        PillLooks looks;
        for (const SessionPointer &known : panels.data.sessions().values()) {
            const Session &of = known->session;
            looks.set("agent", of.agent, {"brand:" + of.agent, PillLook::Shows::Icon, {}});
            looks.set("machine", of.machine,
                      {of.machine.contains("laptop") ? "lucide:laptop" : "lucide:server",
                       PillLook::Shows::Icon,
                       {}});
            if (!of.account.isEmpty())
                looks.set("account", of.account,
                          {"lucide:briefcase", PillLook::Shows::Text, of.account.left(1)});
        }
        looks.set("project", "example/shop", {"lucide:store", PillLook::Shows::Name, {}});
        looks.set("project", "example/site", {"lucide:globe", PillLook::Shows::Name, {}});
        wait([&] { return panels.data.hasLooks(); }); // which would take these away
        for (const ChosenLook &chosen : looks.all())
            server.board->setLook(chosen);
        wait([&] { return panels.data.looks() == looks; });
        take(window, "sessions-looks");
        {
            // Not that of the dashboard that was removed, which may still be there.
            SessionListPanel *grouped = nullptr;
            for (QWidget *around = list; !grouped; around = around->parentWidget())
                grouped = qobject_cast<SessionListPanel *>(around);
            const QJsonObject before = grouped->settings();
            grouped->setSettings({{"group", QJsonArray{"project", "machine"}},
                                  {"order", "title"},
                                  {"group_icons", true}});
            take(window, "sessions-group-icons");
            grouped->setSettings(before);
        }
        {
            const SessionPointer shown = *panels.data.sessions().cbegin();
            PillsDialog pills(panels.data, FieldPills::fieldsOf(shown->session), &window);
            pills.show();
            pills.select({GroupLevel::Machine, shown->session.machine});
            pills.findChild<QRadioButton *>("showsText")->click();
            QTest::keyClicks(pills.findChild<QLineEdit *>("text"), "Lap");
            take(pills, "pills");
            IconPicker picker("lucide:laptop", &pills);
            picker.show();
            take(picker, "icon-picker");
        }
        // The pills' window loaded the archived sessions too, and so all of them again.
        wait([&] {
            const SessionPointer checkout = panels.data.sessions().value("claude:checkout");
            return checkout && checkout->session.forge.isEmpty();
        });
        addForges();
        for (const ChosenLook &chosen : looks.all())
            server.board->setLook({chosen.field, chosen.value, {}});
        wait([&] { return panels.data.looks().isEmpty(); });
        testing::FakeForges forges;
        forges.trouble = {
            {"github.com", "github", {"example"}, "rejected", now + std::chrono::hours(1)},
            {"gitlab.example", "gitlab", {}, "rate_limited", now + std::chrono::minutes(20)}};
        server.board->setForges(&forges);
        server.board->tellForgeTroubles();
        wait([&] { return !panels.data.forgeTroubles().isEmpty(); });
        take(window, "sessions-token-trouble");
        forges.trouble.clear();
        server.board->tellForgeTroubles();
        wait([&] { return panels.data.forgeTroubles().isEmpty(); });
        server.board->setForges(nullptr);
        window.resize(1500, 900);
        take(window, "sessions-wide");
        testing::useLook(panels.data, {.equalHeights = true}, {.edges = false});
        take(window, "sessions-equal-heights");
        testing::useRows(panels.data, {});
        quickFilters(window, panels);
        {
            const std::unique_ptr<mirante::PanelWidget> told(
                panels.registry.type("notifications").createWidget(nullptr));
            told->setSettings({});
            told->resize(900, 420);
            told->show();
            auto *notices = told->findChild<RowListView *>("notificationList");
            wait([&] { return notices->model()->rowCount() > 1; });
            take(*told, "notifications");
            told->resize(420, 420);
            take(*told, "notifications-narrow");
        }
        window.findChild<NotificationsButton *>()->click();
        if (auto *popup = window.findChild<QWidget *>("notificationsPopup")) {
            auto *notices = popup->findChild<RowListView *>("notificationList");
            wait([&] { return notices->model()->rowCount() > 1; });
            take(*popup, "notifications-popup");
            popup->close();
        }
        auto *panel = window.findChild<SessionListPanel *>();
        testing::useLook(panels.data, {.summary = false});
        panel->setSettings({{"group", QJsonArray{"category", "status"}}});
        take(window, "sessions-by-category");
        testing::useLook(panels.data,
                         {.branches = SessionLook::Branches::Hidden, .summary = false});
        panel->setSettings({{"group", QJsonArray()}});
        take(window, "sessions-pulls-beside");
        // Less and less room for the numbers, and then for the pills.
        for (const int width : {1220, 1070, 950}) {
            window.resize(width, 700);
            take(window, QStringLiteral("sessions-%1").arg(width));
        }
        window.resize(560, 800);
        take(window, "sessions-pulls-beside-narrow");
        window.resize(1500, 900);
        testing::useLook(panels.data, {.summary = false});
        panel->setSettings({{"group", QJsonArray{"status"}}, {"order", "status"}});
        take(window, "sessions-by-status");
        testing::useLook(panels.data, {});
        panel->setSettings(
            {{"group", QJsonArray()},
             {"order", "title"},
             {"filter", QJsonObject{{"category", QJsonObject{{"include", QJsonArray{"Client work",
                                                                                    "Gone"}}}}}}});
        list->setCurrentIndex(list->model()->index(1, 0)); // the pills on a selected row
        take(window, "sessions-filtered");
        panel->setSettings(
            {{"filter",
              QJsonObject{{"project", QJsonObject{{"include", QJsonArray{"nothing"}}}}}}});
        take(window, "sessions-empty");
        panel->setSettings({});
        window.resize(560, 800);
        take(window, "sessions-narrow");
        window.resize(1200, 760);

        const QModelIndex session = list->model()->index(2, 0);
        list->setCurrentIndex(session);
        QMenu menu;
        panel->fillMenu(&menu, session);
        menu.adjustSize();
        take(menu, "session-menu");
        {
            Session two;
            two.agent = "claude";
            two.accountId = "0a1b";
            two.open = {
                "https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB", {}};
            LinkTemplates templates;
            templates.set(two.accountId, "https://example.com/{link}");
            panels.data.setLinkTemplates(templates);
            QMenu links;
            SessionCommands::addOpen(&links, panels.data, two);
            panels.data.setLinkTemplates({});
            links.adjustSize();
            take(links, "session-menu-both-links");
        }

        for (const auto &[agent, id] :
             {std::pair{"claude", "checkout"}, std::pair{"claude", "release"},
              std::pair{"claude", "feeds"}, std::pair{"claude", "nobody"},
              std::pair{"codex", "import"}, std::pair{"antigravity", "tides"}}) {
            SessionDetails *details =
                panels.windows.open(QLatin1String(agent) + QLatin1Char(':') + QLatin1String(id));
            auto *timeline = details->findChild<RowListView *>("timeline");
            if (QLatin1String(id) != "nobody")
                wait([&] { return timeline->model()->rowCount() > 1; });
            else
                wait([&] { return details->findChild<QWidget *>("noSession"); });
            take(*details, QStringLiteral("details-") + id);
            if (QLatin1String(id) == "checkout") {
                details->resize(480, 760);
                take(*details, "details-narrow");
                auto *rest = details->findChild<QScrollArea *>("sessionInfo")->verticalScrollBar();
                rest->setValue(rest->maximum());
                take(*details, "details-narrow-timeline");
                details->resize(980, 700);
            }
            details->close();
        }
        tasks(window, panels);
        howWorkStands(window, panels);
        pullsInDetails(panels);
        setAside(window, panels);

        SessionListSettings settings;
        settings.filter.status.exclude = {"ended"};
        settings.filter.project.include = {"example/shop", "example/gone"};
        PanelSettingsDialog form(panels.data, settings, &window,
                                 mirante::PanelLook{"Shop", "#ec4899"});
        form.show();
        take(form, "filter-form");
        auto *tabs = form.findChild<QTabWidget *>("pages");
        tabs->setCurrentIndex(1);
        take(form, "filter-form-place");
        tabs->setCurrentIndex(2);
        take(form, "filter-form-view");
        auto *order = form.findChild<QComboBox *>("order");
        order->setCurrentIndex(order->findText("Status"));
        auto *finished = form.findChild<QComboBox *>("finished");
        finished->setCurrentIndex(finished->findText("Finished last"));
        take(form, "filter-form-view-status");
        tabs->setCurrentIndex(3);
        form.findChild<QComboBox *>("groupColoring")->setCurrentIndex(1);
        take(form, "filter-form-colors");
        tabs->setCurrentIndex(0);
        form.resize(380, 620);
        take(form, "filter-form-narrow");
        tabs->setCurrentIndex(2);
        take(form, "filter-form-view-narrow");
        form.hide();
        PanelSettingsDialog lines(panels.data, FilterSettings(),
                                  {GroupLevel::Machine, GroupLevel::Account}, &window);
        lines.show();
        take(lines, "filter-form-lines");
        lines.hide();
        CategoriesDialog categories(nullptr, AppPaths(data.path()), "Home", &window);
        categories.showCategories(panels.data.categories().categories);
        categories.show();
        wait([&] { return categories.findChild<QLabel *>("problem")->isVisible(); });
        categories.findChild<QLabel *>("problem")->hide(); // nobody was asked
        take(categories, "categories");
        categories.hide();
        AccountsDialog accounts(panels.data, &window);
        accounts.show();
        wait([&] { return accounts.findChild<QLabel *>("hint")->isVisible(); }); // it has asked
        take(accounts, "accounts-none");
        accounts.showAccounts(
            {{"1", "claude", "work", {{"desktop", "~/.claude-work"}, {"laptop", "~/.claude"}}},
             {"2",
              "claude",
              {},
              {{"desktop", "Claude Desktop"},
               {"desktop", "~/.claude"},
               {"laptop", "~/.claude-personal"}}},
             {"3", "codex", {}, {{"desktop", "~/.codex"}}}});
        take(accounts, "accounts");
        accounts.hide();

        panels.choice.known.append({"two", "Laptop", server.place(), true, {}});
        panels.choice.offer = 1;
        emit panels.choice.changed();
        take(window, "main-collector-away");
        panels.choice.offer = -1;
        panels.choice.known[0].name = "The collector in the room under the stairs, beside it";
        panels.choice.known[1].name = "The office on the other side of the long street";
        panels.choice.known.append({"three", "Attic", {}, false, "does not answer"});
        emit panels.choice.changed();
        auto *button = window.findChild<CollectorButton *>();
        emit button->menu()->aboutToShow();
        button->menu()->adjustSize();
        take(*button->menu(), "collector-menu");
        panels.choice.known.resize(1);
        panels.choice.known[0].name = "Home";
        emit panels.choice.changed();

        // The other panels, with room.
        mirante::DashboardStore &store = window.store();
        mirante::LayoutNode layout = *store.layout(window.current());
        mirante::LayoutNode hours = layout.children[1].children[1];
        mirante::LayoutNode activity = layout.children[1].children[0];
        layout.children = {activity, hours};
        layout.sizes = {1, 1};
        store.setLayout(window.current(), layout);
        wait([&] {
            auto *shown = window.findChild<RowListView *>("hoursList");
            return shown && shown->isVisible() && shown->model()->rowCount() > 3;
        });
        take(window, "activity-hours");
        layout.sizes = {1, 3};
        store.setLayout(window.current(), layout);
        take(window, "activity-narrow");
        twoHours(window, panels, layout);

        panels.data.setPaused(true);
        take(window, "paused");
        emit button->menu()->aboutToShow();
        button->menu()->adjustSize();
        take(*button->menu(), "collector-menu-paused");
        panels.data.setPaused(false);
        wait([&] { return panels.data.isLive(); });
        panels.choice.known[0].address = "127.0.0.1:1"; // nothing answers there
        panels.data.client().reconnect();
        wait([&] { return !panels.data.isLive(); });
        take(window, "offline");
        window.close();
    }

    // A dashboard with few sessions, which the README and the website show first.
    void calm() const
    {
        busymotion::setOn(false); // so that every run draws the same
        testing::TestServer server(LiveStream::Timing(), QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        const QList<Event> events = samples::fewEvents(now);
        server.board->apply(events);
        for (const QString &account : samples::kAccounts)
            server.board->setAccountName(account, account);
        server.board->tick();
        for (const Event &event : events) // no badges "New"
            server.board->handleNoticesOf(event.agent + u':' + event.sessionId);
        for (const auto &[field, value, icon] :
             {std::tuple{"project", "example/shop", "lucide:store"},
              std::tuple{"project", "example/site", "lucide:globe"},
              std::tuple{"project", "example/notes", "lucide:notebook"}})
            server.board->setLook({field, value, {icon, PillLook::Shows::Name, {}}});
        for (const auto &[field, value, icon] : {std::tuple{"machine", "laptop", "lucide:laptop"},
                                                 std::tuple{"machine", "desktop", "lucide:monitor"},
                                                 std::tuple{"account", "work", "lucide:briefcase"},
                                                 std::tuple{"account", "home", "lucide:house"},
                                                 std::tuple{"agent", "claude", "brand:claude"},
                                                 std::tuple{"agent", "codex", "brand:codex"}})
            server.board->setLook({field, value, {icon, PillLook::Shows::Icon, {}}});

        const QTemporaryDir data;
        testing::RealPanels panels(server.place(), testing::kToken,
                                   testing::TestServer::identity().fingerprint());
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        panels.data.start();
        window.start();
        testing::useLook(panels.data, {.title = SessionLook::Title::Beside,
                                       .agent = SessionLook::Field::Icon,
                                       .machine = SessionLook::Field::Icon,
                                       .pills = SessionLook::Pills::Right,
                                       .progress = SessionLook::Progress::Numbers,
                                       .progressWithoutText = true,
                                       .wideBars = true,
                                       .branches = SessionLook::Branches::Hidden,
                                       .pulls = SessionLook::Pulls::Hidden,
                                       .context = SessionLook::Context::Hidden,
                                       .summary = false});
        mirante::DashboardStore &store = window.store();
        const QString main = window.current();
        store.setDetails(main, "Main", "#eab308");
        for (const auto &[name, color] :
             {std::pair{"By Project", "#3b82f6"}, std::pair{"Favorites", "#ec4899"}}) {
            mirante::Dashboard other;
            other.name = QLatin1String(name);
            other.color = QLatin1String(color);
            window.openDashboard(store.add(other));
        }
        window.openDashboard(main);

        const auto cell = [](const char *type, const QJsonObject &settings,
                             const QString &background = {}) {
            mirante::LayoutNode node;
            node.panel = mirante::Panel{.id = mirante::newId(),
                                        .type = QLatin1String(type),
                                        .title = {},
                                        .settings = settings,
                                        .hidesHeader = true,
                                        .background = background};
            return node;
        };
        const auto split = [](Qt::Orientation dir, std::vector<mirante::LayoutNode> children,
                              std::vector<double> sizes) {
            mirante::LayoutNode node;
            node.kind = mirante::LayoutNode::Kind::Split;
            node.dir = dir;
            node.children = std::move(children);
            node.sizes = std::move(sizes);
            return node;
        };
        const auto counts = [&cell](const char *group, bool hasIcons) {
            return cell(
                "counts",
                {{"group", QJsonArray{group}}, {"centered", true}, {"group_icons", hasIcons}},
                mirante::framecolor::kOfWindow);
        };
        store.setLayout(main,
                        split(Qt::Vertical,
                              {split(Qt::Horizontal,
                                     {counts("project", true), counts("status", false)}, {4, 5}),
                               split(Qt::Horizontal,
                                     {cell("sessions", {{"group", QJsonArray{"account"}},
                                                        {"group_icons", true},
                                                        {"order", "status"},
                                                        {"needs_input_first", true}}),
                                      cell("details", {{"timeline_beside", false}})},
                                     {3, 2})},
                              {1, 8}));
        window.resize(1500, 800);
        WindowColor painter;
        painter.add(&window);
        painter.setColor(QColor(theme == "dark" ? "#2c3b57" : "#d0e2f7"));
        auto *list = window.findChild<SessionListPanel *>();
        wait([&] { return panels.data.isLive() && panels.data.hasLooks(); });
        wait([&] { return panels.data.sessions().size() == 5; });
        for (const SessionPointer &known : panels.data.sessions().values())
            panels.data.put(samples::withForge(known->session, now));
        list->showItem("claude:few-taxes");
        auto *timeline = window.findChild<RowListView *>("timeline");
        wait([&] { return timeline && timeline->model()->rowCount() > 0; });
        // They show for a moment after a change of the size.
        for (auto *area : window.findChildren<QAbstractScrollArea *>())
            area->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        take(window, "calm");
        busymotion::setOn(true);
        window.close();
    }

    // The usage of the accounts (M13), wide and narrow, and why there is none.
    void usage() const
    {
        testing::RealPanels panels;
        const Time now = currentTime();
        Session session;
        session.id = "claude:shop";
        session.agent = "claude";
        session.account = "work";
        session.accountId = "a1";
        session.state = SessionState::Working;
        panels.data.put(session);
        const auto reading = [now](const char *agent, const char *id, const char *place) {
            UsageReading reading;
            reading.agent = QLatin1String(agent);
            reading.accountId = QLatin1String(id);
            reading.accountPlace = QLatin1String(place);
            reading.machine = "laptop";
            reading.takenAt = now - std::chrono::minutes(4);
            return reading;
        };
        const Time soon = now + std::chrono::minutes(130);
        const Time later = now + std::chrono::hours(75);
        UsageReading work = reading("claude", "a1", "~/.claude-work");
        work.limits = {{.minutes = 300, .used = 84, .resetsAt = soon},
                       {.minutes = 10080, .used = 40, .resetsAt = later},
                       {.minutes = 10080, .scope = "Fable", .used = 97, .resetsAt = later}};
        UsageReading home = reading("claude", "a2", "~/.claude");
        home.takenAt = now - std::chrono::minutes(45);
        home.limits = {{.minutes = 300, .used = 24, .resetsAt = now - std::chrono::minutes(5)},
                       {.minutes = 10080, .used = 60, .resetsAt = later}};
        UsageReading codex = reading("codex", "b1", "~/.codex");
        codex.limits = {{.minutes = 43200, .used = 12, .resetsAt = now + std::chrono::days(20)}};
        UsageReading agy = reading("antigravity", "c1", "~/.gemini");
        agy.limits = {{.minutes = 300, .scope = "Gemini Models", .used = 0},
                      {.minutes = 10080, .scope = "Gemini Models"}};
        UsageReading key = reading("claude", "a3", "~/.claude-key");
        key.trouble = UsageReading::Trouble::NoPlan;
        panels.data.setUsage(CollectorData::PartState::Loaded, {work, home, codex, agy, key});
        const std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type("usage").createWidget(nullptr));
        panel->setSettings({});
        if (QWidget *button = panel->headerWidget()) // it is the frame's, and there is none here
            button->hide();
        panel->resize(760, 460);
        panel->show();
        take(*panel, "usage");
        panel->resize(380, 460);
        take(*panel, "usage-narrow");
        panel->resize(240, 460);
        take(*panel, "usage-very-narrow");
        panel->hide();

        // Under its button in the toolbar.
        const QTemporaryDir data;
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        window.resize(1200, 760);
        window.start();
        window.findChild<QAction *>("toolbarUsage")->trigger();
        take(window, "usage-button");
        if (auto *popup = window.findChild<QWidget *>("usagePopup")) {
            take(*popup, "usage-popup");
            popup->close();
        }
        window.close();

        UsageSettingsDialog dialog(panels.data, {}, nullptr,
                                   mirante::PanelLook{"Accounts", "#3b82f6"});
        dialog.show();
        take(dialog, "usage-settings");
        dialog.hide();
    }

    // How busy the computers are, wide and narrow, and the panel's settings.
    void computers() const
    {
        testing::RealPanels panels;
        const Time now = currentTime();
        const auto load = [now](const char *name, std::optional<int> cpu, std::optional<int> memory,
                                std::chrono::seconds age) {
            MachineLoad load{
                .cpu = cpu, .memory = memory, .machine = QLatin1String(name), .takenAt = now - age};
            // An hour that ends at the newest reading, with a pause in it.
            QList<LoadReading> before;
            const auto wave = [](int newest, int i, int length) {
                const double swing = std::sin(i * 6.28 / length) + 0.4 * std::sin(i * 1.7);
                return std::clamp(newest + int(18 * swing) - i / 4, 0, 100);
            };
            for (int i = 119; i > 0; --i) {
                if (i > 70 && i < 82)
                    continue;
                LoadReading reading{.takenAt = load.takenAt - i * std::chrono::seconds(30)};
                if (cpu)
                    reading.cpu = wave(*cpu, i, 23);
                if (memory)
                    reading.memory = wave(*memory, i, 90);
                before.append(reading);
            }
            load.addToHistory(before);
            return load;
        };
        using namespace std::chrono_literals;
        panels.data.setMachineLoads(CollectorData::PartState::Loaded,
                                    {load("attic", 62, 71, 47min), load("build-server", 97, 83, 9s),
                                     load("desktop", 4, 38, 21s), load("laptop", 81, 96, 3s),
                                     load("nas", std::nullopt, 24, 12s)});
        const std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type("computers").createWidget(nullptr));
        panel->setSettings({});
        if (QWidget *button = panel->headerWidget()) // it is the frame's, and there is none here
            button->hide();
        for (const auto &[width, name] :
             {std::pair{1100, "computers-very-wide"}, std::pair{760, "computers"},
              std::pair{500, "computers-less-wide"}, std::pair{380, "computers-narrow"},
              std::pair{200, "computers-very-narrow"}}) {
            panel->resize(width, 260);
            panel->show();
            take(*panel, name);
        }
        panel->setSettings({{"view", "bars"}});
        panel->resize(760, 260);
        take(*panel, "computers-bars");
        panel->hide();

        ComputersSettingsDialog dialog(panels.data, {}, nullptr,
                                       mirante::PanelLook{"Computers", {}});
        dialog.show();
        take(dialog, "computers-settings");
        dialog.hide();
    }

    // The counts of the groups in every view, with one to three levels, wide and narrow, and the
    // panel's settings.
    void counts() const
    {
        testing::TestServer server(LiveStream::Timing(), QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        server.board->addCategory("Client work", "#3b82f6");
        server.board->addCategory("Side projects", "#22c55e");
        server.board->setProjectCategory("example/shop", 1);
        server.board->apply(samples::events(now));
        server.board->tick();
        testing::RealPanels panels(server.place(), testing::kToken,
                                   testing::TestServer::identity().fingerprint());
        panels.data.start();
        wait([&] { return panels.data.isLive(); });
        const std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type("counts").createWidget(nullptr));
        if (QWidget *button = panel->headerWidget()) // it is the frame's, and there is none here
            button->hide();
        for (const CountsView view : kCountsViews) {
            for (const auto &[group, levels] :
                 {std::pair{QJsonArray{"state"}, "one"},
                  std::pair{QJsonArray{"project", "state"}, "two"},
                  std::pair{QJsonArray{"machine", "project", "state"}, "three"}}) {
                panel->setSettings({{"group", group}, {"view", toText(view)}});
                for (const auto &[width, size] :
                     {std::pair{900, "wide"}, std::pair{480, "medium"}, std::pair{240, "narrow"}}) {
                    panel->resize(width, 520);
                    panel->show();
                    take(*panel, QStringLiteral("counts-%1-%2-%3").arg(toText(view), levels, size));
                }
            }
        }
        for (const CountsView view : kCountsViews) {
            panel->setSettings({{"view", toText(view)}, {"centered", true}});
            panel->resize(900, 260);
            take(*panel, QStringLiteral("counts-%1-centered").arg(toText(view)));
        }
        server.board->setLook({"project", "example/shop", {.icon = "lucide:store", .text = {}}});
        wait([&] { return !panels.data.looks().isEmpty(); });
        for (const CountsView view : kCountsViews) {
            for (const auto &[group, name] : {std::pair{QJsonArray{"project"}, "project"},
                                              std::pair{QJsonArray{"agent", "project"}, "agent"}}) {
                panel->setSettings({{"view", toText(view)},
                                    {"group", group},
                                    {"centered", view == CountsView::Boxes},
                                    {"group_icons", true}});
                take(*panel, QStringLiteral("counts-%1-icons-%2").arg(toText(view), name));
            }
        }
        server.board->setLook({"project", "example/shop", {}});
        wait([&] { return panels.data.looks().isEmpty(); });
        panel->hide();

        // In their cells: with a name, without one, and with the title bar hidden and over it.
        const mirante::PanelType &type = panels.registry.type("counts");
        QWidget cells;
        auto *column = new QVBoxLayout(&cells);
        QList<mirante::CellFrame *> frames;
        for (const char *name : {"Projects", "", "Hidden", "Over the panel"}) {
            auto *frame = new mirante::CellFrame(&cells);
            mirante::PanelWidget *counts = type.createWidget(frame);
            counts->setSettings({{"group", QJsonArray{"project"}}, {"centered", true}});
            frame->setType(type.name(), type.icon(), type.hue());
            frame->setTitle(QString::fromLatin1(name), true);
            frame->setBody(counts);
            frame->setHeaderWidget(counts->headerWidget());
            frame->setCounts(counts->counts());
            frame->setMaximizeButtonVisible(true);
            frame->setHeaderHidden(frames.size() >= 2);
            column->addWidget(frame);
            frames << frame;
        }
        cells.resize(600, 520);
        cells.show();
        settle();
        QTest::mousePress(frames.last()->findChild<QWidget *>("headerEdge"), Qt::LeftButton);
        take(cells, "counts-title-bars");
        for (const char *background : {"#d0e2f7", "#2c3b57", ""}) {
            for (mirante::CellFrame *frame : std::as_const(frames))
                frame->setBackground(QLatin1String(background));
            if (*background)
                take(cells, QStringLiteral("counts-background-%1").arg(background + 1));
        }
        cells.hide();

        // The rows that flash after a click on a box, at their strongest.
        const std::unique_ptr<mirante::PanelWidget> list(
            panels.registry.type("sessions").createWidget(nullptr));
        if (QWidget *button = list->headerWidget())
            button->hide();
        list->setSettings({});
        list->resize(900, 420);
        list->show();
        settle();
        busymotion::setOn(false); // then the color stands still
        QStringList working;
        for (const SessionPointer &known : panels.data.sessions()) {
            if (known->session.state == SessionState::Working)
                working << known->session.id;
        }
        emit panels.data.flashWanted(working, "#3b82f6");
        take(*list, "counts-flash");
        busymotion::setOn(true);
        list->hide();

        const SessionCountsSettings settings;
        SessionFilter mine;
        mine.project.include = {"example/site"};
        SessionFilter whole;
        whole.status = {{"working"}, {"ended"}};
        whole.project.include = {"example/shop"};
        whole.machine.exclude = {"laptop"};
        const AttentionChoices &choices = panels.data.attention();
        FilterAround around{{{"a", "Mine", texts::filterParts(mine, choices), true}},
                            {},
                            texts::filterParts(whole, choices)};
        around.faceOf = [&panels](const texts::FilterPart &part) {
            return filtericons::faceOf(part.field, part.value, panels.data.looks(),
                                       panels.data.attention());
        };
        PanelSettingsDialog dialog(panels.data, settings, nullptr, mirante::PanelLook{"Counts", {}},
                                   around);
        dialog.show();
        take(dialog, "counts-settings");
        dialog.findChild<QCheckBox *>("usesDashboardFilter")->click();
        take(dialog, "counts-settings-without-dashboard");
        dialog.findChild<QCheckBox *>("usesDashboardFilter")->click();
        dialog.findChild<QComboBox *>("filterFrom")->setCurrentIndex(1);
        take(dialog, "counts-settings-other-filter");
        dialog.findChild<QTabWidget *>()->setCurrentIndex(2);
        auto *shownAs = dialog.findChild<QComboBox *>("countsView");
        for (const CountsView view : kCountsViews) {
            shownAs->setCurrentIndex(shownAs->findData(int(view)));
            take(dialog, "counts-settings-view-" + toText(view));
        }
        dialog.hide();
    }

    // The quick filters of the toolbar, and the filter of a dashboard.
    void quickFilters(MainWindow &window, testing::RealPanels &panels) const
    {
        const QSize before = window.size();
        window.findChild<QToolButton *>("quickFilter-project")->click();
        if (auto *popup = window.findChild<QWidget *>("quickFilterPopup")) {
            take(*popup, "quick-filter-projects");
            popup->close();
        }
        auto *marks = window.findChild<QToolButton *>("quickFilter-switches");
        marks->click();
        if (auto *popup = marks->findChild<QWidget *>("quickFilterPopup")) {
            take(*popup, "quick-filter-marks");
            popup->close();
        }
        SessionFilter filter;
        filter.project.include = {"example/shop"};
        filter.status.exclude = {"ended"};
        filter.switches.exclude = {"favorite"};
        filter.active.include = {"now"};
        panels.data.setQuickFilter(filter);
        window.store().setFilter(window.current(),
                                 {{"agent", QJsonObject{{"include", QJsonArray{"claude"}}}}});
        take(window, "quick-filters");
        window.resize(800, 600);
        take(window, "quick-filters-narrow");
        window.resize(before);
        filter.project.include = {"nothing"};
        panels.data.setQuickFilter(filter);
        take(window, "quick-filters-empty");
        panels.data.setQuickFilter({});
        window.store().setFilter(window.current(), {});

        DashboardFilterDialog dialog(panels.data, filter, &window);
        dialog.show();
        take(dialog, "dashboard-filter");
    }

    // Two Hours panels of the same day: as they count today, and with the waits and without the
    // background (M19). Then the tooltips that say what a session's line and its hours count.
    void twoHours(MainWindow &window, testing::RealPanels &panels, mirante::LayoutNode layout) const
    {
        mirante::DashboardStore &store = window.store();
        mirante::LayoutNode waits = layout.children[1];
        waits.panel->id = mirante::newId();
        waits.panel->title = QStringLiteral("Hours, also waiting");
        HoursCount count;
        count.waiting = true;
        count.background = false;
        waits.panel->settings = {{"count", count.toJson()}};
        const mirante::LayoutNode before = layout;
        layout.children = {layout.children[1], waits};
        layout.sizes = {1, 1};
        store.setLayout(window.current(), layout);
        const auto lists = [&] { return window.findChildren<RowListView *>("hoursList"); };
        wait([&] {
            const QList<RowListView *> shown = lists();
            return shown.size() == 2 && std::ranges::all_of(shown, [](const RowListView *list) {
                       return list->isVisible() && list->model()->rowCount() > 3;
                   });
        });
        take(window, "hours-two");

        // What the tooltips say, each drawn as a tooltip is.
        QStringList tips;
        const Time now = currentTime();
        for (const QString &id : {QStringLiteral("claude:notes"), QStringLiteral("claude:old"),
                                  QStringLiteral("claude:site")}) {
            if (const SessionPointer known = panels.data.find(id))
                tips << SessionParts::statusToolTip(known->session, now);
        }
        for (const RowListView *list : lists()) {
            auto *delegate = qobject_cast<RowDelegate *>(list->itemDelegate());
            for (int row = 0; row < std::min(list->model()->rowCount(), 3); ++row) {
                const QModelIndex index = list->model()->index(row, 0);
                const RowDrawing drawing =
                    delegate->arrange(index, list->viewport()->width(), list->viewport()->width(),
                                      delegate->styleOf(*list));
                for (const RowPart &part : drawing.parts) {
                    if (!part.toolTip.isEmpty() && part.text.contains(QLatin1String("min")) &&
                        !tips.contains(part.toolTip))
                        tips << part.toolTip;
                }
            }
        }
        QWidget sheet;
        auto *column = new QVBoxLayout(&sheet);
        for (const QString &tip : std::as_const(tips)) {
            auto *label = new QLabel(tip, &sheet);
            label->setForegroundRole(QPalette::ToolTipText);
            label->setBackgroundRole(QPalette::ToolTipBase);
            label->setAutoFillBackground(true);
            label->setFrameShape(QFrame::Box);
            label->setMargin(4);
            column->addWidget(label, 0, Qt::AlignLeft);
        }
        sheet.show();
        take(sheet, "tooltips-idle-and-hours");
        sheet.hide();

        FilterSettings settings;
        settings.count = count;
        PanelSettingsDialog form(panels.data, settings, {GroupLevel::Machine, GroupLevel::Account},
                                 &window);
        form.show();
        take(form, "filter-form-hours");
        form.findChild<QTabWidget *>("pages")->setCurrentIndex(3);
        take(form, "filter-form-hours-time");
        form.resize(380, 620);
        take(form, "filter-form-hours-narrow");
        form.hide();
        store.setLayout(window.current(), before);
    }

    // A list of tasks that is fresh, old, and may be out of date after a compaction, in the details
    // window and in the session list.
    // The backgrounds of the rows, and the panel with the details.
    void colorsAndDetails(MainWindow &window, testing::RealPanels &panels) const
    {
        auto *panel = window.findChild<SessionListPanel *>();
        const QJsonObject original = panel->settings();
        const QSize size = window.size();
        window.resize(1700, 950);
        panel->setSettings(
            {{"group", QJsonArray{"project"}}, {"order", "title"}, {"group_colouring", "each"}});
        take(window, "sessions-colors");
        panel->setSettings({{"group", QJsonArray{"project"}},
                            {"order", "title"},
                            {"group_colouring", "one"},
                            {"group_colour", "#8b5cf6"}});
        testing::useLook(panels.data, {});
        panel->showItem("claude:checkout");
        take(window, "sessions-one-color");
        detailsPanel(window, panels);
        testing::useLook(panels.data, {});
        panel->setSettings(original);
        window.resize(size);
        settle();
    }

    // The groups side by side: with room, without, and with headings in them.
    void columns(MainWindow &window, testing::RealPanels &panels) const
    {
        auto *panel = window.findChild<SessionListPanel *>();
        const QJsonObject original = panel->settings();
        const QSize size = window.size();
        window.resize(1700, 950);
        testing::useLook(panels.data, {});
        panel->setSettings({{"group", QJsonArray{"project"}},
                            {"group_view", "columns"},
                            {"group_icons", true},
                            {"order", "title"},
                            {"pinned", QJsonArray{"project=example%2Fsite"}}});
        panel->showItem("claude:checkout");
        take(window, "sessions-columns");
        testing::useLook(panels.data, {});
        panel->setSettings({{"group", QJsonArray{"status"}},
                            {"group_view", "columns"},
                            {"group_colouring", "each"},
                            {"collapsed", QJsonArray{"status=failed", "status=working"}}});
        take(window, "sessions-columns-by-state");
        panel->setSettings({{"group", QJsonArray{"category", "project"}},
                            {"group_view", "columns"},
                            {"group_colouring", "each"}});
        window.resize(1700, 600);
        settle();
        for (auto *column : panel->findChildren<SessionColumnView *>())
            column->verticalScrollBar()->setValue(150); // the heading stays
        take(window, "sessions-columns-headings");
        window.resize(1700, 950);
        panel->setSettings(original);
        testing::useLook(panels.data, {});
        window.resize(size);
        settle();
    }

    // The groups in tabs: with and without colors, more than fit, and with headings in them.
    void groupTabs(MainWindow &window, testing::RealPanels &panels) const
    {
        auto *panel = window.findChild<SessionListPanel *>();
        const QJsonObject original = panel->settings();
        const QSize size = window.size();
        window.resize(1500, 900);
        testing::useLook(panels.data, {});
        panel->setSettings({{"group", QJsonArray{"project"}},
                            {"group_view", "tabs"},
                            {"group_icons", true},
                            {"order", "title"},
                            {"pinned", QJsonArray{"project=example%2Fsite"}}});
        panel->showItem("claude:checkout");
        take(window, "sessions-tabs");
        panel->setSettings({{"group", QJsonArray{"category", "project"}},
                            {"group_view", "tabs"},
                            {"group_colouring", "each"}});
        take(window, "sessions-tabs-headings");
        panel->setSettings({{"group", QJsonArray{"status"}},
                            {"group_view", "tabs"},
                            {"group_colouring", "each"},
                            {"group_tab", "status=working"}});
        window.resize(1000, 700);
        take(window, "sessions-tabs-narrow");
        panel->setSettings(original);
        testing::useLook(panels.data, {});
        window.resize(size);
        settle();
    }

    // The details in a panel of their own, for one session and for none.
    void detailsPanel(MainWindow &window, testing::RealPanels &panels) const
    {
        const QString before = window.current();
        const auto cell = [](const QString &id, const QString &type) {
            mirante::LayoutNode node;
            node.panel = mirante::Panel{id, type, QString(), {}};
            return node;
        };
        mirante::Dashboard dashboard;
        dashboard.name = "Details";
        dashboard.layout.kind = mirante::LayoutNode::Kind::Split;
        dashboard.layout.children = {cell("list", "sessions"), cell("details", "details")};
        dashboard.layout.sizes = {1, 1};
        const QString id = window.store().add(dashboard);
        window.openDashboard(id);
        take(window, "details-panel-empty");
        window.selectSession("claude:checkout");
        take(window, "details-panel");
        const QSize size = window.size();
        window.resize(2 * size.width(), size.height());
        const auto all = window.findChildren<SessionDetailsPanel *>();
        // Other dashboards can have one too.
        auto *panel = *std::ranges::find_if(all, &QWidget::isVisible);
        take(window, "details-panel-wide");
        panel->setSettings({{"timeline_beside", false}});
        take(window, "details-panel-timeline-under");
        panel->setSettings({{"timeline", false}});
        take(window, "details-panel-no-timeline");
        panel->setSettings({});
        // One with a title of mine, in a panel that is pinned to it.
        const Session original = panels.data.find("claude:checkout")->session;
        Session renamed = original;
        renamed.isRenamed = true;
        renamed.originalTitle = std::exchange(renamed.title, "My own title");
        panels.data.put(renamed);
        panel->setPinned(true);
        take(window, "details-panel-pinned-renamed");
        panel->setPinned(false);
        panels.data.put(original);
        mirante::LayoutNode dark = *window.store().layout(id);
        mirante::layout::forEachPanel(dark,
                                      [](mirante::Panel &each) { each.background = "#2c3b57"; });
        window.store().setLayout(id, dark);
        take(window, "details-panel-background");
        testing::onDialogShown("panelDialog", [this](QWidget *dialog) {
            take(*dialog, "details-panel-settings");
            qobject_cast<QDialog *>(dialog)->reject();
        });
        panel->edit();
        window.resize(size);
        window.openDashboard(before);
        window.store().remove(id);
    }

    void tasks(MainWindow &window, testing::RealPanels &panels) const
    {
        const QString id = QStringLiteral("claude:prices");
        const Session original = panels.data.find(id)->session;
        const Time now = currentTime();
        SessionDetails *details = panels.windows.open(id);
        auto *note = details->findChild<QLabel *>("tasksNote");
        const auto show = [&](const Session &session, const QString &name) {
            panels.data.put(session);
            const QString expected = SessionParts::tasksOutOfDate(session, now);
            wait(
                [&] { return note->text().startsWith(expected.isEmpty() ? "Updated" : expected); });
            take(*details, "details-tasks-" + name);
        };
        Session session = original;
        session.tasksAt = now - std::chrono::minutes(2);
        session.compactedAt = kNoTime;
        show(session, "fresh");
        session.tasksAt = now - std::chrono::hours(3);
        session.tasks[4].startedAt = session.tasksAt;
        show(session, "old");
        session.tasksConfirmedAt = now - std::chrono::minutes(20);
        show(session, "confirmed");
        session.tasksConfirmedAt = kNoTime;
        session.compactedAt = now - std::chrono::minutes(140);
        show(session, "out-of-date");
        take(window, "sessions-tasks-out-of-date");
        session.state = SessionState::Ended;
        show(session, "out-of-date-ended");
        session.compactedAt = kNoTime;
        session.state = SessionState::Idle;
        show(session, "stopped");
        // Its own figure beside its list, which says more than the steps do.
        session = original;
        session.state = SessionState::Working;
        session.tasks[1].status = Task::Status::Failed;
        session.tasks[2].status = Task::Status::InProgress;
        session.tasks[2].startedAt = now - std::chrono::minutes(9);
        session.tasks[3].status = session.tasks[4].status = Task::Status::Pending;
        session.tasksAt = now - std::chrono::minutes(9);
        session.compactedAt = kNoTime;
        Progress &progress = session.progress.emplace();
        progress.percent = 70;
        progress.isGuess = true;
        progress.etaSeconds = 26 * 60;
        progress.now = "Third run of the checks, then the release";
        session.progressAt = now;
        show(session, "own-share");
        take(window, "sessions-tasks-own-share");
        // The progress without its text, and the wide bars, of two sessions.
        const Session other = panels.data.find("claude:feeds")->session;
        Session second = other;
        second.progress = Progress{.percent = 35, .etaSeconds = 2 * 60 * 60, .now = "The feeds"};
        second.progressAt = now;
        panels.data.put(second);
        using Line = SessionLook::Progress;
        testing::useLook(panels.data, {.progress = Line::Numbers, .progressWithoutText = true});
        take(window, "sessions-progress-numbers");
        testing::useLook(
            panels.data,
            {.progress = Line::Numbers, .progressWithoutText = true, .wideBars = true});
        take(window, "sessions-progress-numbers-wide");
        testing::useLook(panels.data, {.progress = Line::Numbers});
        take(window, "sessions-progress-numbers-text");
        testing::useLook(panels.data, {.progressWithoutText = true});
        take(window, "sessions-progress-line-without-text");
        // One line for a session, also for one that stopped before its list was done.
        Session stopped = session;
        stopped.state = SessionState::Idle;
        stopped.progress.reset();
        panels.data.put(stopped);
        testing::useLook(panels.data, {.title = SessionLook::Title::Beside,
                                       .pills = SessionLook::Pills::Right,
                                       .progress = Line::Numbers,
                                       .progressWithoutText = true,
                                       .wideBars = true,
                                       .branches = SessionLook::Branches::Hidden,
                                       .context = SessionLook::Context::Hidden,
                                       .summary = false});
        // One with neither a list nor a report has a piece for each job of its checks.
        const Session quiet = panels.data.find("claude:notes")->session;
        Session onlyChecks = quiet;
        PullStatus pull;
        pull.url = "https://github.com/example/tools/pull/150";
        pull.number = 150;
        pull.state = "open";
        Checks &checks = pull.checks.emplace();
        checks.state = "running";
        checks.total = 7;
        checks.passed = 3;
        checks.failed = 1;
        checks.running = 2;
        checks.queued = 1;
        checks.etaSeconds = 36 * 60 + 30;
        checks.jobs = {
            {.name = "changes", .state = "passed"},
            {.name = "format", .state = "passed"},
            {.name = "docs", .state = "passed"},
            {.name = "lint", .state = "failed"},
            {.name = "windows",
             .state = "running",
             .startedAt = now - std::chrono::minutes(30),
             .tookSeconds = 40 * 60},
            {.name = "linux", .state = "running", .stepsDone = 6, .steps = 20, .step = "Build"},
            {.name = "package", .state = "queued"}};
        pull.polledAt = now;
        RepoStatus &repo = onlyChecks.forge.emplaceBack();
        repo.repo = "github.com/example/tools";
        repo.pulls = {pull};
        panels.data.put(onlyChecks);
        const QSize usual = window.size();
        window.resize(1600, usual.height());
        take(window, "sessions-progress-column");
        // Only the one with a title that leaves the shortest bar no room has a ring.
        Session longTitle = second;
        longTitle.title += QStringLiteral(" and also of every other page that has a list of them, "
                                          "with their pictures and prices");
        panels.data.put(longTitle);
        take(window, "sessions-progress-column-long-title");
        panels.data.put(second);
        panels.data.put(quiet);
        window.resize(usual);
        panels.data.put(session);
        testing::useLook(panels.data, {.wideBars = true});
        take(window, "sessions-progress-wide");
        testing::useLook(panels.data, {});
        panels.data.put(other);
        // Only the pieces and the count are gray, as the report still counts.
        session.compactedAt = now - std::chrono::minutes(1);
        show(session, "own-share-out-of-date");
        take(window, "sessions-tasks-own-share-out-of-date");
        details->close();
        panels.data.put(original);
    }

    // How the pull requests stand while the session is at work, beside a question, in the minute
    // after a stop, and once the session left it so.
    void howWorkStands(MainWindow &window, testing::RealPanels &panels) const
    {
        using Kind = WorkStatus::Kind;
        using Reason = WorkStatus::Reason;
        const Time now = currentTime();
        QList<Session> originals;
        const auto change = [&](const QString &id, auto how) {
            Session session = panels.data.find(id)->session;
            originals.append(session);
            how(session);
            panels.data.put(session);
        };
        // "prices" works on its conflict, as withForge() worked out. "checkout" asks something
        // beside a failed check.
        change("claude:checkout", [](Session &session) {
            session.work = WorkStatus{Kind::PullBlocked,
                                      Reason::ChecksFailed,
                                      "https://github.com/example/shop/pull/123",
                                      {}};
        });
        change("claude:feeds", [&](Session &session) {
            session.state = SessionState::Finished;
            session.stateSince = now - std::chrono::seconds(20);
            session.subagents = 0;
            session.status = statusOf(session);
            session.work = WorkStatus{
                Kind::ReadyToMerge, Reason::None, "https://github.com/example/site/pull/21", {}};
        });
        change("claude:notes", [&](Session &session) {
            session.state = SessionState::Finished;
            session.stateSince = now - std::chrono::minutes(3);
            session.status = statusOf(session);
            session.work = WorkStatus{Kind::PullBlocked,
                                      Reason::Conflict,
                                      "https://github.com/example/tools/pull/9",
                                      {},
                                      true};
        });
        auto *panel = window.findChild<SessionListPanel *>();
        using Status = SessionLook::Status;
        const SessionLook inWords = testing::onOneLine({.status = Status::Label, .summary = false});
        SessionLook below = inWords;
        below.title = SessionLook::Title::Below;
        panel->setSettings({{"group", QJsonArray()}});
        testing::useLook(panels.data, inWords);
        take(window, "sessions-work");
        // Two finished sessions, where no pull request shows: one only has to be merged, and the
        // other is, as withForge() worked out.
        const Session finished = panels.data.find("claude:feeds")->session;
        Session ready = finished;
        ready.work->isLeft = true;
        panels.data.put(ready);
        SessionLook withoutPulls = inWords;
        withoutPulls.pulls = SessionLook::Pulls::Hidden;
        testing::useLook(panels.data, withoutPulls);
        take(window, "sessions-merged");
        window.resize(560, 800);
        take(window, "sessions-merged-narrow");
        window.resize(1200, 760);
        panels.data.put(finished);
        testing::useLook(panels.data, testing::onOneLine({.summary = false}));
        take(window, "sessions-work-state-symbols");
        testing::useLook(panels.data, below);
        take(window, "sessions-title-below");
        testing::useLook(panels.data, {.summary = false});
        take(window, "sessions-state-by-title");
        window.resize(560, 800);
        take(window, "sessions-state-by-title-narrow");
        testing::useLook(panels.data, below);
        take(window, "sessions-title-below-narrow");
        SessionLook left = testing::everyPart();
        left.title = SessionLook::Title::Below;
        left.pills = SessionLook::Pills::Left;
        testing::useLook(panels.data, left);
        take(window, "sessions-pills-left-narrow");
        window.resize(1200, 760);
        take(window, "sessions-pills-left");
        left.title = SessionLook::Title::Beside;
        testing::useLook(panels.data, left);
        take(window, "sessions-pills-left-beside");
        // The title below, with each look of the status and both places of the pills.
        for (const auto &[status, name] :
             {std::pair{Status::Label, "label"}, std::pair{Status::Symbol, "circle"},
              std::pair{Status::SymbolAndLabel, "both"}}) {
            for (const bool isLeft : {true, false}) {
                testing::useLook(panels.data, {.status = status,
                                               .pills = isLeft ? SessionLook::Pills::Left
                                                               : SessionLook::Pills::Right,
                                               .summary = false});
                take(window, QStringLiteral("sessions-below-%1-%2")
                                 .arg(QLatin1StringView(name),
                                      isLeft ? QStringLiteral("left") : QStringLiteral("right")));
            }
        }
        window.resize(560, 800);
        testing::useLook(panels.data, inWords);
        take(window, "sessions-work-narrow");
        testing::useLook(panels.data,
                         testing::onOneLine({.status = Status::Symbol, .summary = false}));
        take(window, "sessions-symbols-narrow");
        window.resize(1200, 760);
        take(window, "sessions-symbols");
        testing::useLook(panels.data, testing::onOneLine({.context = SessionLook::Context::Hidden,
                                                          .lastActivity = false}));
        take(window, "sessions-state-symbols-no-numbers");
        testing::useLook(panels.data, {});
        SessionDetails *details = panels.windows.open("claude:prices");
        wait(
            [&] { return details->findChild<RowListView *>("timeline")->model()->rowCount() > 1; });
        take(*details, "details-work");
        details->close();
        panel->setSettings({});
        for (const Session &session : std::as_const(originals))
            panels.data.put(session);
    }

    // Checks that run, and some of an older commit, with a pull request for each branch.
    void pullsInDetails(testing::RealPanels &panels) const
    {
        const QString id = QStringLiteral("claude:checkout");
        const Session original = panels.data.find(id)->session;
        Session session = original;
        session.repos.clear();
        session.forge.clear();
        const auto add = [&](const QString &branch, int number, const QString &title, int passed,
                             int running, int queued) -> PullStatus & {
            Repo repo;
            repo.dir = branch;
            repo.repo = QStringLiteral("github.com/example/shop");
            repo.branch = branch;
            repo.touchedAt = panels.data.asOf();
            repo.changedAt = panels.data.asOf();
            session.repos.append(repo);
            PullStatus pull;
            pull.number = number;
            pull.url = QStringLiteral("https://github.com/example/shop/pull/%1").arg(number);
            pull.title = title;
            pull.state = QStringLiteral("open");
            pull.polledAt = panels.data.asOf();
            Checks &checks = pull.checks.emplace();
            checks.passed = passed;
            checks.running = running;
            checks.queued = queued;
            checks.total = passed + running + queued;
            session.forge.append({repo.dir, repo.repo, {}, {pull}, {}, {}});
            return session.forge.last().pulls.last();
        };
        PullStatus &conflicting =
            add("clock-report", 56, "Record the clock of each report", 79, 0, 0);
        conflicting.mergeable = QStringLiteral("conflicting");
        conflicting.isUnpushed = true;
        add("price-filter", 57, "Filter the products by their price", 78, 0, 0).isUnpushed = true;
        add("search-page", 70, "Search in the names and the descriptions", 5, 27, 90);
        panels.data.put(session);
        SessionDetails *details = panels.windows.open(id);
        settle();
        take(*details, "details-pull-requests");
        details->close();
        panels.data.put(original);
        // The window goes only now, and the next picture opens the same session again.
        settle();
    }

    // A question that is set aside, in the list and in the details.
    void setAside(MainWindow &window, testing::RealPanels &panels) const
    {
        const QString id = QStringLiteral("claude:checkout");
        const Session original = panels.data.find(id)->session;
        SessionDetails *details = panels.windows.open(id);
        auto *button = details->findChild<QToolButton *>("asideButton");
        Session session = original;
        session.wait = QStringLiteral("question");
        panels.data.put(session);
        wait([&] { return button->text() == SessionCommands::asideText(); });
        take(*details, "details-can-be-set-aside");
        session.status = {SessionStatus::Kind::SetAside};
        panels.data.put(session);
        wait([&] { return button->text() == SessionCommands::takeBackText(); });
        take(*details, "details-set-aside");
        take(window, "sessions-set-aside");
        details->close();
        panels.data.put(original);
    }

    // What I say of sessions by hand: the levels and switches of the collector, and one of each
    // that this version does not know.
    void attention() const
    {
        testing::TestServer server(LiveStream::Timing(), QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        server.board->apply(samples::events(now));
        for (const QString &account : samples::kAccounts)
            server.board->setAccountName(account, account);
        server.board->tick();
        lookAtSome(*server.board);
        testing::RealPanels panels(server.place(), testing::kToken,
                                   testing::TestServer::identity().fingerprint());
        panels.data.start();
        wait([&] {
            return panels.data.isLive() && !panels.data.sessions().isEmpty() &&
                   !panels.data.attention().isEmpty();
        });
        AttentionChoices choices = panels.data.attention();
        choices.levels.append({.id = "later",
                               .name = "Later",
                               .about = "A level of a newer collector.",
                               .icon = "lucide:no-such-icon"});
        choices.switches.append({.id = "shared",
                                 .name = "Shared",
                                 .about = "A switch of a newer collector.",
                                 .icon = "lucide:users"});
        panels.data.setAttentionChoices(choices);
        for (const SessionPointer &known : panels.data.sessions().values())
            panels.data.put(samples::withForge(known->session, now));
        const auto say = [&](const QString &id, const QString &level, const QString &note,
                             std::chrono::hours ago, const QStringList &switches = {}) {
            Session session = panels.data.find("claude:" + id)->session;
            const bool isMuted = level == "muted";
            if (!level.isEmpty()) {
                session.attention = SessionAttention{.level = level,
                                                     .note = note,
                                                     .since = now - ago,
                                                     .counts = false,
                                                     .dimmed = isMuted,
                                                     .held = isMuted || level == "on_hold"};
            }
            // As the collector does with what On Hold leaves out.
            if (level == "on_hold" && session.state == SessionState::NeedsInput)
                session.status = {SessionStatus::Kind::SetAside};
            session.switches = switches;
            panels.data.put(session);
        };
        using std::chrono::hours;
        say("checkout", "on_hold", "waits for the design team", hours(12 * 24));
        say("taxes", "on_hold", {}, hours(3), {"ongoing"});
        say("prices", "priority", {}, hours(1), {"favorite"});
        say("feeds", "muted", "after the holidays", hours(50));
        say("notes", "muted", {}, hours(1));
        say("release", {}, {}, hours(0), {"ongoing", "favorite", "shared"});
        say("site", {}, {}, hours(0), {"favorite"});
        say("search", "later", "a level that the app does not know", hours(26));

        const std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type("sessions").createWidget(nullptr));
        panel->show();
        for (QToolButton *button : panel->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
            button->hide(); // it belongs in the header of a cell
        for (const SessionLayout &layout : panels.data.layouts().set().layouts()) {
            QString id = layout.id;
            id.replace(u'_', u'-');
            panel->setSettings({{"layout", layout.id}, {"group", QJsonArray()}});
            panel->resize(1100, 820);
            take(*panel, "attention-" + id);
            panel->resize(420, 900);
            take(*panel, "attention-" + id + "-narrow");
        }
        panel->resize(1100, 900);
        panel->setSettings({{"group", QJsonArray{"status"}}});
        take(*panel, "attention-by-status");
        panel->setSettings({{"group", QJsonArray{"attention"}}});
        take(*panel, "attention-by-attention");

        QMenu menu;
        SessionCommands::addCategory(&menu, panels.data, {panels.data.find("claude:taxes")});
        SessionCommands::addAttention(&menu, panels.data, {panels.data.find("claude:taxes")});
        SessionCommands::addArchive(&menu, panels.data, {panels.data.find("claude:taxes")});
        take(menu, "attention-menu");
        take(*menu.findChild<QMenu *>("attentionMenu"), "attention-submenu");

        AttentionNoteDialog note("waits for the design team", false);
        note.show();
        take(note, "attention-note");
        note.hide();

        SessionDetails *details = panels.windows.open("claude:checkout");
        wait([&] { return details->findChild<QToolButton *>("attentionButton")->isVisible(); });
        take(*details, "attention-details");
        details->resize(520, 760);
        take(*details, "attention-details-narrow");
        details->close();

        details = panels.windows.open("claude:site");
        wait([&] { return details->findChild<QToolButton *>("attentionButton")->isVisible(); });
        take(*details, "attention-details-favorite");
        details->close();

        SessionListSettings settings;
        settings.filter.attention.include = {"on_hold"};
        settings.filter.switches.include = {"favorite"};
        settings.filter.switches.exclude = {"ongoing"};
        PanelSettingsDialog form(panels.data, settings, nullptr);
        form.show();
        take(form, "attention-filter");
        form.hide();
    }

    // Each built-in session layout, over the same sessions. "Shop" is a list whose sessions are of
    // one project.
    void layouts() const
    {
        testing::TestServer server(LiveStream::Timing(), QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        server.board->addCategory("Client work", "#3b82f6");
        server.board->setProjectCategory("example/shop", 1);
        server.board->apply(samples::events(now));
        for (const QString &account : samples::kAccounts)
            server.board->setAccountName(account, account);
        server.board->tick();
        lookAtSome(*server.board);
        testing::RealPanels panels(server.place(), testing::kToken,
                                   testing::TestServer::identity().fingerprint());
        panels.data.start();
        wait([&] { return panels.data.isLive() && !panels.data.sessions().isEmpty(); });
        for (const SessionPointer &known : panels.data.sessions().values())
            panels.data.put(samples::withForge(known->session, now));
        const std::unique_ptr<mirante::PanelWidget> panel(
            panels.registry.type("sessions").createWidget(nullptr));
        panel->show();
        // Its button for the filter belongs in the header of a cell.
        for (QToolButton *button : panel->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
            button->hide();
        for (const SessionLayout &layout : panels.data.layouts().set().layouts()) {
            QString id = layout.id;
            id.replace(u'_', u'-');
            panel->setSettings({{"layout", layout.id}});
            panel->resize(1100, 900);
            take(*panel, "layout-" + id);
            panel->resize(420, 900);
            take(*panel, "layout-" + id + "-narrow");
            panel->setSettings(
                {{"layout", layout.id},
                 {"group", QJsonArray()},
                 {"filter",
                  QJsonObject{{"project", QJsonObject{{"include", QJsonArray{"example/shop"}}}}}}});
            panel->resize(1100, 420);
            take(*panel, "layout-" + id + "-shop");
        }

        // The other places of the project, with an icon for some of them.
        for (const auto &[project, icon] :
             {std::pair{"example/shop", "lucide:store"}, std::pair{"example/site", "lucide:globe"}})
            server.board->setLook(
                {"project", project, {QLatin1String(icon), PillLook::Shows::Name, {}}});
        wait([&] { return !panels.data.looks().of("project", "example/site").icon.isEmpty(); });
        using Place = SessionLook::ProjectPlace;
        panel->setSettings({{"group", QJsonArray{"account"}}});
        for (const auto &[place, name] :
             {std::pair{Place::Pills, "pills"}, std::pair{Place::Picture, "picture"},
              std::pair{Place::AfterTitle, "after-title"}}) {
            for (const char *of : {"full", "compact", "calm"}) {
                SessionLook look = SessionLayoutSet().find(QLatin1String(of))->look;
                look.projectPlace = place;
                testing::useLook(panels.data, look);
                panel->resize(1100, 700);
                take(*panel, QStringLiteral("project-%1-%2").arg(QLatin1String(name), of));
                panel->resize(420, 700);
                take(*panel, QStringLiteral("project-%1-%2-narrow").arg(QLatin1String(name), of));
            }
        }
    }

    // The window for them, with a built-in one and with one of the user's own.
    void layoutsWindow() const
    {
        SessionLayoutSet set;
        const QString own = set.add("Quiet", {.agent = SessionLook::Field::Icon,
                                              .branches = SessionLook::Branches::UpTo3,
                                              .pulls = SessionLook::Pulls::ChecksUnlessPassed});
        SessionLayouts layouts;
        layouts.change(set);
        layouts.setLists([own] { return QStringList{{}, own, own, SessionLayoutSet::kCalm}; });
        for (const auto &[id, name] :
             {std::pair{QString(SessionLayoutSet::kFull), "full"},
              std::pair{QString(SessionLayoutSet::kCompact), "compact"}, std::pair{own, "own"}}) {
            SessionLayoutsDialog window(layouts, id, {}, nullptr);
            window.show();
            take(window, QStringLiteral("session-layouts-") + name);
        }
        SessionLayoutDialog dialog(*set.find(own), {}, set.rows(), 2, nullptr);
        dialog.show();
        dialog.resize(1040, 720); // the screen here is smaller
        take(dialog, "session-layout");
        dialog.findChild<QRadioButton *>("previewNarrow")->click();
        take(dialog, "session-layout-narrow");
        dialog.findChild<QRadioButton *>("previewWide")->click();
        dialog.resize(1000, 600); // of a small laptop
        take(dialog, "session-layout-small");
        SessionLayoutDialog column({.name = "One line",
                                    .look = {.title = SessionLook::Title::Beside,
                                             .account = SessionLook::Field::Icon,
                                             .agent = SessionLook::Field::Icon,
                                             .pills = SessionLook::Pills::Right,
                                             .progress = SessionLook::Progress::Numbers,
                                             .progressWithoutText = true,
                                             .wideBars = true,
                                             .branches = SessionLook::Branches::Hidden,
                                             .context = SessionLook::Context::Hidden}},
                                   {}, set.rows(), 0, nullptr);
        column.show();
        column.resize(1440, 720); // as it opens where the screen has the room
        take(column, "session-layout-progress-column");
        SessionLayoutDialog summary({.name = "Summary",
                                     .look = {.branches = SessionLook::Branches::Hidden,
                                              .pulls = SessionLook::Pulls::Summary}},
                                    {}, set.rows(), 0, nullptr);
        summary.show();
        summary.resize(1040, 720);
        take(summary, "session-layout-pulls-summary");
        summary.findChild<QRadioButton *>("previewNarrow")->click();
        take(summary, "session-layout-pulls-summary-narrow");
    }

    // Connecting to collectors and pairing machines, with short names and with the longest.
    void collectors() const
    {
        const QTemporaryDir data;
        const AppPaths paths(data.path());
        for (const auto &[kind, home, laptop] :
             {std::tuple{"", QStringLiteral("Home"), QStringLiteral("laptop")},
              std::tuple{"-long",
                         QStringLiteral("The collector in the room under the stairs, beside the "
                                        "fuse"),
                         QStringLiteral("DESKTOP-WITH-THE-LONGEST-NAME-THAT-ANYBODY-EVER-GAVE-TO-"
                                        "A-PC")}}) {
            const auto name = [kind](const char *of) { return QLatin1String(of) + kind; };
            const auto key = [](char of) { return Fingerprint::ofPublicKey(QByteArray(1, of)); };
            const HostPort place{"192.0.2.7", 47611};

            ConnectDialog connecting(paths);
            connecting.show();
            take(connecting, name("connect-looking"));
            connecting.showFound({{key('a'), home, "1.0", true, false, {place}},
                                  {key('b'), "Office", "1.0", false, true, {place}},
                                  {key('c'), "Attic", "1.0", false, false, {place}}},
                                 {});
            take(connecting, name("connect"));
            connecting.showNumber("123456", home);
            take(connecting, name("connect-number"));
            connecting.hide();
            // "Work without it too", where this computer's collector ran before.
            ConnectDialog asSecondary(paths);
            asSecondary.offerSecondary(
                {.wasUsed = true, .become = [](const KnownCollector &) { return QString(); }});
            asSecondary.show();
            asSecondary.showFound({{key('a'), home, "1.0", true, false, {place}}}, {});
            asSecondary.findChild<QAbstractButton *>("secondary")->click();
            take(asSecondary, name("connect-secondary"));
            asSecondary.hide();
            // A secondary that takes other computers, picked as it is open: never copied from, so
            // no tick for it.
            const QList<CollectorPairer::Candidate> withSecondary{
                {key('d'), laptop, "1.0", true, false, {place}, home},
                {key('a'), home, "1.0", false, true, {place}, {}}};
            ConnectDialog ofSecondary(paths);
            ofSecondary.offerSecondary(
                {.wasUsed = false, .become = [](const KnownCollector &) { return QString(); }});
            ofSecondary.show();
            ofSecondary.findChild<QAbstractButton *>("secondary")->click();
            ofSecondary.showFound(withSecondary, {});
            take(ofSecondary, name("connect-of-secondary"));
            ofSecondary.hide();
            ConnectDialog uiOfSecondary(paths); // the UI's, which offers no secondary
            uiOfSecondary.show();
            uiOfSecondary.showFound(withSecondary, {});
            take(uiOfSecondary, name("connect-of-secondary-ui"));
            uiOfSecondary.hide();
            ConnectDialog none(paths);
            none.show();
            none.showFound({}, {});
            none.findChild<QLineEdit *>("address")->setText("not an address");
            none.findChild<QAbstractButton *>("next")->click();
            take(none, name("connect-none"));
            none.hide();

            PairMachineDialog pairing(nullptr);
            PairingState state;
            state.isOpen = true;
            state.secondsLeft = 252;
            pairing.showState(state);
            pairing.show();
            take(pairing, name("pair-machine-no-code"));
            state.link = PairingLink{{QHostAddress("192.0.2.10"), QHostAddress("198.51.100.4")},
                                     47611,
                                     home,
                                     key('a')}
                             .toString();
            pairing.showState(state);
            take(pairing, name("pair-machine"));
            state.request = {"r1", laptop, "123456", false};
            pairing.showState(state);
            take(pairing, name("pair-machine-number"));
            state.request = {"r2", "phone", "123456", false, false, true};
            pairing.showState(state);
            take(pairing, name("pair-viewer-number"));
            pairing.showState({false, 0, "paired", {}});
            take(pairing, name("pair-machine-done"));
            pairing.hide();

            const Time now = currentTime();
            MachinesDialog machines(nullptr, home, [] { return nullptr; });
            Machine phone{4, "phone", false, false, now, now};
            phone.isViewer = true;
            machines.showMachines({{1, "tower", true, true, now, now},
                                   {2, laptop, false, false, now, now - std::chrono::hours(30)},
                                   {3, "server", false, false, now, kNoTime},
                                   phone});
            machines.show();
            take(machines, name("machines"));
            // docs/protocol.md, "Stepping down": a secondary that asks, and the question.
            Machine asking{2, laptop, false, false, now, now};
            asking.secondary = "allowed";
            asking.stepDown = "asked";
            machines.showMachines({{1, "tower", true, true, now, now},
                                   asking,
                                   {3, "server", false, false, now, kNoTime}});
            take(machines, name("machines-step-down"));
            const auto takeQuestion = [&](const QString &picture) {
                auto *look = new QTimer(&machines);
                QObject::connect(look, &QTimer::timeout, look, [&, look, picture] {
                    for (QWidget *widget : QApplication::topLevelWidgets()) {
                        auto *box = qobject_cast<QMessageBox *>(widget);
                        if (box && box->isVisible() && box->objectName() == "confirmStepDown") {
                            look->stop();
                            take(*box, picture);
                            box->reject();
                            look->deleteLater();
                        }
                    }
                });
                look->start(20);
                machines.findChild<QAbstractButton *>("stepDown")->click();
            };
            takeQuestion(name("machines-step-down-question"));
            asking.stepDown = "took_place";
            asking.tookPlaceAt = now - std::chrono::days(3);
            machines.showMachines({{1, "tower", true, true, now, now}, asking});
            takeQuestion(name("machines-took-place-question"));
            machines.hide();

            const QList<ForgeToken> known{
                {"1", "github.com", "github", {}, {}, "works", {}},
                {"2", "github.com", "github", {}, {laptop, "example-work"}, "rejected", now},
                {"3", "gitlab.example", "gitlab", {}, {"team"}, "rate_limited", now},
                {"4", "gitlab.com", "gitlab", {}, {}, "new", {}}};
            ForgeTokensDialog tokens(nullptr, home);
            tokens.showTokens(known);
            tokens.show();
            take(tokens, name("tokens"));
            tokens.hide();
            ForgeTokenDialog adding(nullptr, {}, known);
            adding.show();
            take(adding, name("token-add"));
            adding.findChild<QLineEdit *>("token")->setText("SECRET");
            adding.findChild<QAbstractButton *>("save")->click();
            take(adding, name("token-add-twice"));
            adding.hide();
            ForgeTokenDialog editing(nullptr, known.at(1), known);
            editing.show();
            take(editing, name("token-edit"));
            editing.hide();

            QString error;
            PairedList(paths).change(
                [&](PairedList::Content &content) {
                    const auto known = [&](char of, const QString &called, bool isLocal) {
                        return KnownCollector{
                            key(of), called, isLocal, "r", "u", {}, HostPort{"127.0.0.1", 1},
                            {},      {}};
                    };
                    content.collectors = {known('a', home, false), known('b', "Office", false),
                                          known('c', "tower", true)};
                    content.collectors[0].byHand = {{"home.example", 47611}, place};
                },
                &error);
            CollectorWatch watch(paths, TokenKind::Ui);
            watch.start(&error);
            CollectorsDialog list(watch, paths);
            list.show();
            wait([&] {
                return std::ranges::none_of(watch.links(), [](const auto &link) {
                    return link->state() == CollectorLink::State::Looking;
                });
            });
            take(list, name("collectors"));
            list.hide();
        }
    }

    static void wait(const std::function<bool()> &until,
                     const std::source_location &place = std::source_location::current())
    {
        QElapsedTimer timer;
        timer.start();
        while (!until() && timer.elapsed() < 10000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(1);
        }
        if (!until())
            qWarning("gave up waiting in line %u", unsigned(place.line()));
        settle();
    }

    // The hooks of the agents' accounts. The hook has to be built, beside this program.
    void accounts() const
    {
        const QTemporaryDir folderOfThem;
        const AppPaths paths(folderOfThem.filePath(QStringLiteral("data")));
        const QString home = folderOfThem.filePath(QStringLiteral("home"));
        QDir().mkpath(home);
        AgentsDialog none(paths, home);
        none.show();
        take(none, "claude-none");
        none.hide();

        const QString main = home + "/.claude";
        const QString work = home + "/.claude-work";
        const QString broken = home + "/.claude-with-a-long-name-for-an-account-of-somebody";
        for (const QString &one : {main, work, broken})
            QDir().mkpath(one + "/projects");
        QDir().mkpath(home + "/.codex/sessions");
        QDir().mkpath(home + "/.codex-work/sessions");
        const QByteArray path = qgetenv("PATH");
        if (!highraven::testing::putFakeCodex(folderOfThem.filePath(QStringLiteral("codex"))))
            qWarning("no stand-in for Codex");
        QDir().mkpath(home + "/.gemini/config");
        QDir().mkpath(home + "/.gemini/antigravity");
        for (const AgentFolder &one :
             {AgentFolder{"claude", main}, AgentFolder{"codex", home + "/.codex"},
              AgentFolder{"antigravity", home + "/.gemini/config"}}) {
            const AgentChange made = setUpAgentFolder(paths, one);
            if (!made.error.isEmpty() || !made.notes.isEmpty())
                qWarning("%s", qPrintable(made.error + made.notes.join(QLatin1Char(' '))));
        }
        AgentHooks(claudeHooks(), work,
                   {.hook = home + "/highraven-hook", .dataOption = paths.arguments()})
            .install();
        QFile settings(broken + "/settings.json");
        if (settings.open(QIODevice::WriteOnly))
            settings.write("{");
        settings.close();
        AgentsDialog dialog(paths, home);
        dialog.show();
        auto *list = dialog.findChild<QTreeWidget *>();
        const QStringList names{"claude-installed", "claude-broken", "claude-outdated",
                                "codex-installed",  "codex-new",     "antigravity-installed"};
        for (int row = 0; row < list->topLevelItemCount(); ++row) {
            list->setCurrentItem(list->topLevelItem(row));
            take(dialog, names.value(row));
        }
        const QString fresh = home + "/new";
        QDir().mkpath(fresh);
        dialog.addFolder(fresh);
        take(dialog, "claude-new");
        dialog.hide();
        qputenv("PATH", path);
    }

    // Every page of the settings window, over programs that run in folders of their own.
    void settings() const
    {
        const auto pages = [this](QDialog &dialog, const QString &name) {
            dialog.show();
            auto *list = dialog.findChild<QListWidget *>("pageList");
            auto *shown = dialog.findChild<QStackedWidget *>("pages");
            for (int i = 0, page = 0; i < list->count(); ++i) {
                if (!list->item(i)->flags().testFlag(Qt::ItemIsSelectable))
                    continue; // a heading
                list->setCurrentRow(i);
                const QString file = name + QString::number(++page);
                take(dialog, file);
                auto *cards = shown->currentWidget()->findChild<SettingsPage *>();
                auto *more = cards ? cards->findChild<QToolButton *>("more") : nullptr;
                if (!more)
                    continue;
                more->click();
                take(dialog, file + "-more");
                dialog.findChild<QScrollArea *>(shown->currentWidget()->objectName())
                    ->verticalScrollBar()
                    ->setValue(10000);
                take(dialog, file + "-more-end");
                more->click();
            }
        };
        const QTemporaryDir folderOfThem;
        const AppPaths paths(folderOfThem.filePath(QStringLiteral("data")));
        const QString home = folderOfThem.filePath(QStringLiteral("home"));
        QDir().mkpath(home + "/.claude/projects");
        Watcher watcher(paths, Watcher::Options());
        if (watcher.start() != InstanceLock::Result::Taken)
            qWarning("no Watcher: %s", qPrintable(watcher.errorString()));
        WatcherSettingsDialog ofWatcher(watcher, paths, home);
        pages(ofWatcher, "settings-collector-");
        ofWatcher.hide();

        Collector collector(paths, Collector::Options());
        if (collector.start() != InstanceLock::Result::Taken)
            qWarning("no collector: %s", qPrintable(collector.errorString()));

        // The one app's window, with the collector that runs above as this computer's primary.
        if (QString error; !writeCollectorRole(paths, CollectorRole::Primary, &error))
            qWarning("cannot write the role: %s", qPrintable(error));
        OwnCollector::Options options;
        options.starter.hasService = [] { return false; };
        OwnCollector own(paths, options);
        wait([&] { return !own.starter().status().isEmpty(); });
        WatcherSettingsDialog ofApp(watcher, paths, home, &own);
        wait([&] { return ofApp.isLoaded(); });
        pages(ofApp, "settings-app-");
        // The rows for the phones: open to a change, then turned off by the row above them.
        ofApp.showPage("notifications");
        auto *phones = ofApp.findChild<QComboBox *>("phones");
        phones->setCurrentIndex(1);
        take(ofApp, "settings-app-phones-away");
        auto *computers = ofApp.findChild<QComboBox *>("computers");
        computers->setCurrentIndex(1);
        take(ofApp, "settings-app-phones-off");
        ofApp.findChild<QLineEdit *>("name")->setText("Attic");
        ofApp.showPage(WatcherSettingsDialog::kGeneralPage);
        take(ofApp, "settings-app-restart");
        ofApp.hide();

        // Secondary, of a collector that this computer is paired with, which does not answer.
        QString error;
        PairedList(paths).change(
            [](PairedList::Content &content) {
                content.add({Fingerprint::ofPublicKey("home"),
                             "Home",
                             false,
                             "r",
                             "u",
                             {},
                             HostPort{"127.0.0.1", 1},
                             {},
                             {}});
            },
            &error);
        WatcherSettingsDialog toSecondary(watcher, paths, home, &own);
        wait([&] { return toSecondary.isLoaded(); });
        toSecondary.show();
        toSecondary.showPage(WatcherSettingsDialog::kGeneralPage);
        auto *roles = toSecondary.findChild<QComboBox *>("role");
        roles->setCurrentIndex(roles->findData(int(CollectorRole::Secondary)));
        auto *primary = toSecondary.findChild<QComboBox *>("primary");
        wait([&] { return !primary->itemData(0, Qt::ToolTipRole).toString().isEmpty(); });
        take(toSecondary, "settings-app-to-secondary");
        toSecondary.findChild<QAbstractButton *>("ok")->click();
        const auto *change = toSecondary.findChild<QLabel *>("roleChange");
        wait([&] { return change->text().contains("Waiting"); });
        take(toSecondary, "settings-app-secondary-waiting");
        toSecondary.reject();

        secondary(watcher, home);

        // Off, in a folder with no collector.
        const AppPaths elsewhere(folderOfThem.filePath(QStringLiteral("off")));
        OwnCollector off(elsewhere, options);
        WatcherSettingsDialog ofAppOff(watcher, elsewhere, home, &off);
        ofAppOff.show();
        ofAppOff.showPage(WatcherSettingsDialog::kGeneralPage);
        take(ofAppOff, "settings-app-off");
        auto *role = ofAppOff.findChild<QComboBox *>("role");
        role->setCurrentIndex(role->findData(int(CollectorRole::Primary)));
        take(ofAppOff, "settings-app-off-to-primary");
        ofAppOff.hide();
    }

    // This computer's collector as a secondary of a primary in this process, which copies, is asked
    // to become the primary, and is removed there (docs/one-app.md, "When the primary is gone for
    // good").
    void secondary(Watcher &watcher, const QString &home) const
    {
        const QTemporaryDir folderOfThem;
        const AppPaths there(folderOfThem.filePath(QStringLiteral("home")));
        const AppPaths paths(folderOfThem.filePath(QStringLiteral("laptop")));
        const auto configure = [](const AppPaths &of, const QJsonObject &config) {
            QString error;
            if (!ensurePrivateFolder(of.dataFolder(App::Collector), &error) ||
                !writePrivateFile(of.configFile(App::Collector), QJsonDocument(config).toJson(),
                                  &error))
                qWarning("%s", qPrintable(error));
        };
        configure(there, {{"name", "Home"}, {"listen", "127.0.0.1"}, {"port", 0}});
        Collector primary(there, Collector::Options());
        if (primary.start() != InstanceLock::Result::Taken) {
            qWarning("no primary: %s", qPrintable(primary.errorString()));
            return;
        }
        for (const char *name : {"Work", "Garden"})
            testing::askCollector(there, "POST", "/categories", {{"name", name}});
        testing::askCollector(there, "PUT", "/settings", {{"rules", QJsonObject{{"stuck", "1h"}}}});

        // Paired, as Connect to a Collector does, and allowed as a secondary there.
        PairingDesk &desk = primary.pairing();
        desk.open();
        QObject::connect(&desk, &PairingDesk::changed, &desk, [&desk] {
            const PairingState::Request request = desk.state().request;
            if (!request.id.isEmpty() && !request.isAllowed)
                desk.allow(request.id);
        });
        CollectorPairer pairer(paths);
        QObject::connect(&pairer, &CollectorPairer::numberReady, &pairer,
                         &CollectorPairer::confirm);
        bool paired = false;
        QObject::connect(&pairer, &CollectorPairer::paired, &pairer, [&paired] { paired = true; });
        pairer.connectTo(QStringLiteral("127.0.0.1:%1").arg(primary.port()));
        wait([&paired] { return paired; });
        primary.machines().allowSecondary(primary.machines().list().first().id, true);
        QString error;
        const auto list = PairedList(paths).load(&error);
        if (!list || list->collectors.isEmpty()) {
            qWarning("not paired: %s", qPrintable(error));
            return;
        }
        const KnownCollector known = list->collectors.first();
        PinnedClient client(known.id);
        client.setAddress(QStringLiteral("127.0.0.1"), primary.port());
        client.setToken(known.uiToken);
        client.setHeader(kProtocolHeader, QByteArray::number(protocolVersion()));
        QByteArray token;
        QObject::connect(
            client.send("POST", "/machines/this/secondary"), &PinnedReply::finished, &client,
            [&token](const PinnedAnswer &answer) {
                token =
                    answer.json().value_or(QJsonObject())["collector_token"].toString().toLatin1();
            });
        wait([&token] { return !token.isEmpty(); });
        PairedList(paths).change(
            [&](PairedList::Content &now) {
                if (KnownCollector *found = now.find(known.id))
                    found->collectorToken = token;
            },
            &error);

        configure(paths, {{"name", "Laptop"},
                          {"listen", "127.0.0.1"},
                          {"port", 0},
                          {"role", "secondary"},
                          {"primary",
                           QJsonObject{{"name", "Home"}, {"fingerprint", known.id.toString()}}}});
        Collector::Options options;
        options.primary.newerToken = std::chrono::milliseconds(100);
        Collector laptop(paths, std::move(options));
        if (laptop.start() != InstanceLock::Result::Taken) {
            qWarning("no secondary: %s", qPrintable(laptop.errorString()));
            return;
        }
        const auto copyIs = [&paths](const char *state) {
            return testing::askCollector(paths, "GET", "/settings")
                       .json()
                       .value_or(QJsonObject())
                       .value("copy")
                       .toObject()
                       .value("state") == QLatin1String(state);
        };
        wait([&] { return copyIs("copied"); });
        OwnCollector::Options ownOptions;
        ownOptions.starter.hasService = [] { return false; };
        OwnCollector own(paths, ownOptions);
        wait([&] { return !own.starter().status().isEmpty(); });

        const auto show = [&](const QString &name) {
            WatcherSettingsDialog dialog(watcher, paths, home, &own);
            wait([&] { return dialog.isLoaded(); });
            dialog.show();
            dialog.showPage(WatcherSettingsDialog::kGeneralPage);
            take(dialog, name);
            if (name == "settings-app-secondary") {
                dialog.findChild<QAbstractButton *>("makePrimary")->click();
                auto *question = dialog.findChild<QMessageBox *>("makePrimaryQuestion");
                wait([&] { return question->isVisible(); });
                take(*question, "settings-app-make-primary");
                question->reject();
            }
            dialog.hide();
        };
        show("settings-app-secondary");
        primary.machines().remove(primary.machines().list().first().id);
        wait([&] { return copyIs("revoked"); });
        own.refresh();
        wait([&] { return own.view().lines.size() > 1; });
        show("settings-app-secondary-removed");
    }

    static mirante::DashboardPage *page(const MainWindow &window)
    {
        for (mirante::DashboardPage *page : window.findChildren<mirante::DashboardPage *>()) {
            if (page->isVisible())
                return page;
        }
        return nullptr;
    }

    // Holds a new panel over the first cell.
    void drag(MainWindow &window, double x, double y, const QString &name,
              Qt::KeyboardModifiers modifiers = Qt::NoModifier) const
    {
        mirante::LayoutView *view = page(window)->view();
        const QWidget *cell = view->cellAt({0});
        const QPoint at =
            cell->mapTo(view, QPoint(int(cell->width() * x), int(cell->height() * y)));
        const std::unique_ptr<QMimeData> data = mirante::dragMimeData({"hours", std::nullopt});
        QDragEnterEvent enter(at, Qt::CopyAction, data.get(), Qt::LeftButton, modifiers);
        QApplication::sendEvent(view, &enter);
        QDragMoveEvent move(at, Qt::CopyAction, data.get(), Qt::LeftButton, modifiers);
        QApplication::sendEvent(view, &move);
        take(window, name);
        QDragLeaveEvent leave;
        QApplication::sendEvent(view, &leave);
    }
};

} // namespace

int main(int argc, char *argv[])
{
    // On macOS: stay in the background, so that the user's program keeps the keyboard.
    qputenv("QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM", "1");
    // The system shows its own dialogs itself, whatever OffScreen says.
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication application(argc, argv);
    const std::vector<std::pair<QString, void (Pictures::*)() const>> parts{
        {"windows", &Pictures::all},
        {"sessions", &Pictures::sessions},
        {"calm", &Pictures::calm},
        {"layouts", &Pictures::layouts},
        {"layouts-window", &Pictures::layoutsWindow},
        {"collectors", &Pictures::collectors},
        {"usage", &Pictures::usage},
        {"computers", &Pictures::computers},
        {"counts", &Pictures::counts},
        {"accounts", &Pictures::accounts},
        {"settings", &Pictures::settings},
        {"attention", &Pictures::attention},
        {"window-colors", &Pictures::windowColors}};
    const QStringList wanted = application.arguments().sliced(1);
    const bool isKnown = std::ranges::all_of(wanted.mid(1), [&parts](const QString &name) {
        return std::ranges::any_of(parts, [&name](const auto &part) { return part.first == name; });
    });
    if (wanted.isEmpty() || !isKnown) {
        qWarning("usage: highraven_pictures <folder> [windows] [sessions] [calm] [layouts] "
                 "[layouts-window] [collectors] [usage] [computers] [counts] [accounts] [settings] "
                 "[attention] [window-colors]");
        return 2;
    }
    if (!useSystemTls())
        qWarning("no TLS, so no collector");
    QApplication::setStyle(new PictureStyle);
    QApplication::setQuitOnLastWindowClosed(false);
    OffScreen offScreen;
    application.installEventFilter(&offScreen);
    const QDir folder(wanted.first());
    folder.mkpath(QStringLiteral("."));
    for (const auto &[scheme, theme] :
         {std::pair{Qt::ColorScheme::Light, "light"}, std::pair{Qt::ColorScheme::Dark, "dark"}}) {
        QApplication::styleHints()->setColorScheme(scheme);
        settle();
        const Pictures pictures{folder, QLatin1String(theme)};
        for (const auto &[name, draw] : parts) {
            if (wanted.size() == 1 || wanted.contains(name))
                (pictures.*draw)();
        }
    }
    return 0;
}
