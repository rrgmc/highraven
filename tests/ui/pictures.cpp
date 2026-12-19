// Draws the windows to picture files, to look at them without taking the screen or the keyboard.
// Not a test: build the target highraven_pictures and run it with a folder for the pictures. It
// uses the real platform, whose fonts and style the offscreen one does not have, but shows nothing.
#include "platform/gui/GuiApplication.h"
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
#include "ui/panels/PlaceholderPanel.h"
#include "ui/style/AppStyle.h"

#include <QApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QPainter>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QToolButton>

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

    void all() const
    {
        const QTemporaryDir data;
        PanelRegistry registry;
        addPlaceholderPanels(registry);
        MainWindow window(AppPaths(data.path()), registry);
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
        Pictures{folder, QLatin1String(theme)}.all();
    }
    return 0;
}
