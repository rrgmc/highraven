// Draws the windows to picture files, to look at them without taking the screen or the keyboard.
// Not a test: build the target highraven_pictures and run it with a folder for the pictures. It
// uses the real platform, whose fonts and style the offscreen one does not have, but shows nothing.
#include "../collector/TestServer.h"
#include "RealPanels.h"
#include "platform/gui/GuiApplication.h"
#include "samples/SampleSessions.h"
#include "tray/Tray.h"
#include "tray/TrayPicture.h"
#include "ui/CollectorButton.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardDialog.h"
#include "ui/dashboard/DashboardPage.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/DashboardsDialog.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/dashboard/PanelTypeList.h"
#include "ui/layout/DragMime.h"
#include "ui/layout/LayoutView.h"
#include "ui/layout/LockState.h"
#include "ui/layout/Presets.h"
#include "ui/panels/PanelRegistry.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/CategoriesDialog.h"
#include "ui/sessions/PanelSettingsDialog.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/style/AppStyle.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QThread>
#include <QTimeZone>
#include <QToolButton>

#include <functional>

using namespace highraven;

namespace
{

// Keeps every window off the screen.
class OffScreen : public QObject
{
protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        auto *widget = event->type() == QEvent::Polish ? qobject_cast<QWidget *>(watched) : nullptr;
        if (widget && widget->isWindow())
            widget->setAttribute(Qt::WA_DontShowOnScreen);
        return false;
    }
};

void settle()
{
    for (int i = 0; i < 5; ++i)
        QCoreApplication::processEvents();
}

// The icons of both programs in every state, on a taskbar of this theme: in colour, then as macOS
// shows them, each at 16 and 32 pixels and large.
void drawTrayIcons(const QString &file, bool dark)
{
    using Health = TrayView::Health;
    constexpr int kCell = 190;
    constexpr int kRow = 144;
    QImage sheet(4 * kCell, 4 * kRow, QImage::Format_ARGB32_Premultiplied);
    sheet.fill(dark ? QColor(0x20, 0x20, 0x20) : QColor(0xf0, 0xf0, 0xf0));
    QPainter painter(&sheet);
    int row = 0;
    for (const bool oneColour : {false, true}) {
        for (const App app : {App::Reporter, App::Collector}) {
            int column = 0;
            for (const Health health :
                 {Health::Good, Health::Starting, Health::Waiting, Health::Trouble}) {
                int x = column * kCell + 8;
                for (const int size : {16, 32, 96}) {
                    QImage icon = trayPicture(app, health, oneColour)
                                      .pixmap(QSize(size, size), 1.0)
                                      .toImage();
                    if (size == 96) { // larger than any that the icon holds
                        icon = QImage(size, size, QImage::Format_ARGB32_Premultiplied);
                        icon.fill(Qt::transparent);
                        QPainter large(&icon);
                        paintTrayPicture(large, size, app, health, oneColour);
                    }
                    if (oneColour && dark)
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
        drawTrayIcons(folder.filePath(theme + "-tray-icons.png"), theme == "dark");
        Tray::Program program;
        program.app = App::Reporter;
        program.name = "High Raven Reporter";
        program.look = [] {
            return TrayView{.health = TrayView::Health::Waiting,
                            .lines = {"home: connected", "laptop: not reached, 12 events wait"}};
        };
        program.openUi = [] {};
        program.switches = {
            {.text = "Show &notifications", .state = [] { return true; }, .set = {}},
            {.text = "Start when I &sign in", .state = [] { return false; }, .set = {}}};
        program.stopText = "S&top Reporter";
        program.stop = [] {};
        // No place for an icon: only the menu is drawn.
        TrayPlace none;
        none.isAvailable = [] { return false; };
        Tray tray(program, none, Tray::Timing());
        take(tray.menu(), "tray-menu");
    }

    void all() const
    {
        trays();
        const QTemporaryDir data;
        testing::RealPanels panels;
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        window.start();
        DashboardStore &store = window.store();
        const QString first = window.current();
        take(window, "first-start");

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
        drag(window, 0.5, 0.5, "drop-centre");
        drag(window, 0.95, 0.5, "drop-edge");
        drag(window, 0.5, 0.5, "drop-replace", Qt::ControlModifier);
        window.findChild<QToolButton *>("addPanelButton")->click();
        if (auto *popup = window.findChild<QWidget *>("panelTypePopup")) {
            take(*popup, "add-panel");
            popup->close();
        }
        window.locks().setUnlocked(first, false);

        page(window)->toggleMaximised(page(window)->view()->cellAt({0}));
        take(window, "maximised");
        page(window)->toggleMaximised();

        Dashboard many;
        many.name = "Future";
        many.colour = "#ec4899";
        many.layout = presets::build(3, *store.layout(first));
        for (LayoutNode &row : many.layout.children)
            row.panel = {};
        LayoutNode unknown;
        unknown.panel = Panel{newId(), "graph", "Build times", {}, {}};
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
        window.resize(1200, 760);

        window.detach(second);
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (qobject_cast<DetachedWindow *>(widget))
                take(*widget, "detached");
        }
        window.putBack(second);

        DashboardsDialog dialog(store, [&](const QString &id) { return id != second; }, &window);
        dialog.show();
        take(dialog, "all-dashboards");
        dialog.hide();
        DashboardDialog details("Work", "#3b82f6", &window);
        details.show();
        take(details, "details");
        details.hide();

        for (const QString &id : window.openTabs())
            window.closeTab(id);
        take(window, "nothing-open");
        window.close();
    }

    // The panels and the details window, over a collector with invented sessions.
    void sessions() const
    {
        testing::TestServer server({}, QTimeZone::systemTimeZone());
        const Time now = currentTime();
        server.board.setTime(now);
        server.board->addCategory("Client work", "#3b82f6");
        server.board->addCategory("Side projects", "#22c55e");
        server.board->setProjectCategory("example/shop", 1);
        server.board->apply(samples::events(now));
        server.board->setSessionCategory("claude:site", 2);
        server.board->tick();

        const QTemporaryDir data;
        testing::RealPanels panels(server.url({}), testing::kToken);
        MainWindow window(AppPaths(data.path()), panels.registry, &panels.data);
        panels.data.start();
        window.start();
        wait([&] { return panels.data.isLive(); });
        for (const SessionPointer &known : panels.data.sessions().values())
            panels.data.put(samples::withForge(known->session, currentTime()));
        auto *list = window.findChild<RowListView *>("sessionList");
        wait([&] { return list->model()->rowCount() > 10; });
        wait([&] {
            auto *feed = window.findChild<RowListView *>("activityList");
            return feed && feed->model()->rowCount() > 10;
        });
        take(window, "sessions");
        window.resize(1500, 900);
        take(window, "sessions-wide");
        auto *panel = window.findChild<SessionListPanel *>();
        panel->setSettings({{"group", QJsonArray{"category", "state"}}, {"summaries", false}});
        take(window, "sessions-by-category");
        panel->setSettings(
            {{"group", QJsonArray()},
             {"order", "title"},
             {"filter", QJsonObject{{"category", QJsonObject{{"include", QJsonArray{"Client work",
                                                                                    "Gone"}}}}}}});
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

        for (const char *id : {"checkout", "release", "nobody"}) {
            SessionDetails *details = panels.windows.open(QStringLiteral("claude:") + id);
            auto *timeline = details->findChild<RowListView *>("timeline");
            if (QLatin1String(id) != "nobody")
                wait([&] { return timeline->model()->rowCount() > 1; });
            else
                wait([&] { return details->findChild<QWidget *>("noSession"); });
            take(*details, QStringLiteral("details-") + id);
            if (QLatin1String(id) == "checkout") {
                details->resize(480, 760);
                take(*details, "details-narrow");
            }
            details->close();
        }

        SessionListSettings settings;
        settings.filter.state.exclude = {"ended"};
        settings.filter.project.include = {"example/shop", "example/gone"};
        PanelSettingsDialog form(panels.data, settings, &window);
        form.show();
        take(form, "filter-form");
        form.resize(380, 620);
        take(form, "filter-form-narrow");
        form.hide();
        CategoriesDialog categories(panels.data, &window);
        categories.show();
        take(categories, "categories");
        categories.hide();

        // The other panels, with room.
        DashboardStore &store = window.store();
        LayoutNode layout = *store.layout(window.current());
        LayoutNode hours = layout.children[1].children[1];
        LayoutNode activity = layout.children[1].children[0];
        layout.children = {activity, hours};
        layout.sizes = {1, 1};
        store.setLayout(window.current(), layout);
        wait([&] {
            auto *shown = window.findChild<RowListView *>("hoursList");
            return shown && shown->isVisible() && shown->model()->rowCount() > 3;
        });
        take(window, "activity-hours");

        panels.choice.known[0].address = QUrl("http://127.0.0.1:1"); // nothing answers there
        panels.data.client().reconnect();
        wait([&] { return !panels.data.isLive(); });
        take(window, "offline");
        window.close();
    }

    static void wait(const std::function<bool()> &until)
    {
        QElapsedTimer timer;
        timer.start();
        while (!until() && timer.elapsed() < 10000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(1);
        }
        if (!until())
            qWarning("gave up waiting");
        settle();
    }

    static DashboardPage *page(const MainWindow &window)
    {
        for (DashboardPage *page : window.findChildren<DashboardPage *>()) {
            if (page->isVisible())
                return page;
        }
        return nullptr;
    }

    // Holds a new panel over the first cell.
    void drag(MainWindow &window, double x, double y, const QString &name,
              Qt::KeyboardModifiers modifiers = Qt::NoModifier) const
    {
        LayoutView *view = page(window)->view();
        const QWidget *cell = view->cellAt({0});
        const QPoint at =
            cell->mapTo(view, QPoint(int(cell->width() * x), int(cell->height() * y)));
        const std::unique_ptr<QMimeData> data = dragMimeData({"hours", std::nullopt});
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
    QApplication application(argc, argv);
    if (argc != 2) {
        qWarning("usage: highraven_pictures <folder>");
        return 2;
    }
    QApplication::setStyle(new AppStyle);
    QApplication::setQuitOnLastWindowClosed(false);
    OffScreen offScreen;
    application.installEventFilter(&offScreen);
    const QDir folder(application.arguments().at(1));
    folder.mkpath(QStringLiteral("."));
    for (const auto &[scheme, theme] :
         {std::pair{Qt::ColorScheme::Light, "light"}, std::pair{Qt::ColorScheme::Dark, "dark"}}) {
        QApplication::styleHints()->setColorScheme(scheme);
        settle();
        const Pictures pictures{folder, QLatin1String(theme)};
        pictures.all();
        pictures.sessions();
    }
    return 0;
}
