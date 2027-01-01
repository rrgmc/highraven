#include "../platform_gui/FakeHotkey.h"
#include "../tray/FakeTrayPlace.h"
#include "RealPanels.h"
#include "mirante/dashboard/DashboardPage.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/layout/CellFrame.h"
#include "mirante/dashboard/layout/LayoutView.h"
#include "mirante/dashboard/panels/PanelType.h"
#include "mirante/look/ColorChooser.h"
#include "mirante/look/ColorDot.h"
#include "mirante/look/FrameColor.h"
#include "platform/core/Autostart.h"
#include "support/Wait.h"
#include "ui/AppToolBar.h"
#include "ui/MainWindow.h"
#include "ui/SettingsDialog.h"
#include "ui/UiSettings.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/style/Icons.h"

#include <QAbstractButton>
#include <QAccessible>
#include <QApplication>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

using namespace highraven;

namespace
{

const QColor navy("#2c3b57");
const QColor yellow("#fae59a");

QColor windowOf(const QWidget *widget)
{
    return widget->palette().color(QPalette::Window);
}

QColor baseOf(const QWidget *widget)
{
    return widget->palette().color(QPalette::Base);
}

QColor textOf(const QWidget *widget)
{
    return widget->palette().color(QPalette::ButtonText);
}

} // namespace

class WindowColorTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { folder = std::make_unique<QTemporaryDir>(); }
    void cleanup() { window.reset(); }

    // Text reads on every color that is offered, and a selection that would not stand out from the
    // frame takes the text's color.
    void textReads()
    {
        for (const QString &name : mirante::framecolor::presets()) {
            const QColor color(name);
            QVERIFY2(mirante::framecolor::contrast(color, mirante::framecolor::textOn(color)) >= 7,
                     qPrintable(name));
            QVERIFY(mirante::framecolor::fieldColor(color) != color);
        }
        QPalette app;
        app.setColor(QPalette::Highlight, QColor("#0a60ff"));
        app.setColor(QPalette::HighlightedText, Qt::white);
        QCOMPARE(mirante::framecolor::palette(app, QColor()), app);
        const QPalette onYellow = mirante::framecolor::palette(app, yellow);
        QCOMPARE(onYellow.color(QPalette::Window), yellow);
        QCOMPARE(onYellow.color(QPalette::WindowText), QColor(Qt::black));
        QCOMPARE(onYellow.color(QPalette::Highlight), app.color(QPalette::Highlight));
        const QColor blue("#0b5cf0");
        const QPalette onBlue = mirante::framecolor::palette(app, blue);
        QCOMPARE(onBlue.color(QPalette::ButtonText), QColor(Qt::white));
        QCOMPARE(onBlue.color(QPalette::Highlight), QColor(Qt::white));
        QCOMPARE(onBlue.color(QPalette::HighlightedText), blue);
    }

    // A line icon in the text color of the system turns where it would not be seen. A dot never
    // does.
    void iconsRead()
    {
        const QSize size(16, 16);
        const QIcon line = icons::icon(icons::Icon::Settings);
        const QColor ink = QGuiApplication::palette().color(QPalette::Active, QPalette::WindowText);
        const bool isInkDark = mirante::framecolor::textOn(ink) == QColor(Qt::white);
        const QPalette near = mirante::framecolor::palette({}, isInkDark ? navy : yellow);
        const QPalette far = mirante::framecolor::palette({}, isInkDark ? yellow : navy);
        QCOMPARE(mirante::framecolor::readableIcon(line, size, 1, far).cacheKey(), line.cacheKey());
        const QIcon turned = mirante::framecolor::readableIcon(line, size, 1, near);
        QVERIFY(turned.cacheKey() != line.cacheKey());
        // Read again on the same frame, it is as it should be.
        QCOMPARE(mirante::framecolor::readableIcon(turned, size, 1, near).cacheKey(),
                 turned.cacheKey());
        const QIcon dot = mirante::icons::colorDot(navy);
        QCOMPARE(
            mirante::framecolor::readableIcon(dot, size, 1, mirante::framecolor::palette({}, navy))
                .cacheKey(),
            dot.cacheKey());
    }

    // From the start, in every window, and in nothing else.
    void paintsTheFrame()
    {
        const QPalette app = QApplication::palette();
        start(navy);
        window->newDashboard();
        window->detach(window->current());
        auto *detached = detachedWindow();
        QVERIFY(detached);
        for (QMainWindow *each :
             {static_cast<QMainWindow *>(window.get()), static_cast<QMainWindow *>(detached)}) {
            checkFrame(each, navy);
            QCOMPARE(windowOf(each->centralWidget()), app.color(QPalette::Window));
            const QImage picture = each->grab().toImage();
            const auto *page = each->findChild<mirante::DashboardPage *>();
            QCOMPARE(at(picture, *page, {2, page->height() / 2}), navy); // beside the panels
        }
        QCOMPARE(QApplication::palette(), app);

        // The picture has it too: both rows, up to the edge of the window.
        const QImage picture = window->grab().toImage();
        const auto *bar = window->findChild<QToolBar *>("toolRow");
        QCOMPARE(at(picture, *bar, bar->rect().bottomRight() - QPoint(2, 2)), navy);
    }

    // The tabs of a group of panels lie on the color, and the panels in them do not. Also those
    // that are made later.
    void tabsOfPanelsRead()
    {
        start(navy);
        const QString id = window->current();
        mirante::DashboardStore &store = window->store();
        store.setLayout(id, mirante::layout::addTab(*store.layout(id), {0}, {}, "Later").tree);
        auto *page = window->findChild<mirante::DashboardPage *>();
        auto *tabs = qobject_cast<QTabWidget *>(page->view()->widgetAt({0}));
        QVERIFY(tabs);
        const QColor plain = QApplication::palette().color(QPalette::Window);
        const auto check = [&](const QColor &frame, const QColor &text) {
            QCOMPARE(windowOf(tabs->tabBar()), frame);
            const auto *add = tabs->findChild<QToolButton *>("addTabButton");
            QCOMPARE(textOf(add), text);
            QCOMPARE(windowOf(page->view()->cellAt({0, 0})), plain);
            QVERIFY(!mirante::framecolor::isFramed(page->view()->cellAt({0, 0})));
        };
        check(navy, Qt::white);
        choose(yellow.name());
        check(yellow, Qt::black);
        choose({});
        check(windowOf(tabs), textOf(tabs));
        QVERIFY(!mirante::framecolor::isFramed(tabs->tabBar()));
    }

    // A panel can have the window's color as its background, and then follows it. Its header, and
    // the panels beside it, do not.
    void panelsCanFollow()
    {
        start(navy);
        const QString id = window->current();
        mirante::DashboardStore &store = window->store();
        QString chosen;
        mirante::layout::forEachPanel(*store.layout(id), [&](const mirante::Panel &panel) {
            if (chosen.isEmpty())
                chosen = panel.id;
        });
        mirante::Panel panel = *mirante::layout::findPanel(*store.layout(id), chosen);
        panel.background = mirante::framecolor::kOfWindow;
        store.setPanel(id, panel);
        mirante::CellFrame *cell = nullptr;
        const QColor plain = QApplication::palette().color(QPalette::Base);
        for (mirante::CellFrame *each : window->findChildren<mirante::CellFrame *>()) {
            const auto *widget = qobject_cast<mirante::PanelWidget *>(each->body());
            if (widget && widget->look() && !widget->look()->background.isEmpty())
                cell = each;
            else
                QCOMPARE(baseOf(each->body()), plain);
        }
        QVERIFY(cell);
        const auto check = [&](const QColor &color) {
            QCOMPARE(baseOf(cell->body()), color);
            QCOMPARE(windowOf(cell->body()), color);
            QCOMPARE(textOf(cell->body()), mirante::framecolor::textOn(color));
            QCOMPARE(windowOf(cell), QApplication::palette().color(QPalette::Window));
        };
        check(navy);
        choose(yellow.name());
        check(yellow);
        choose({});
        check(QApplication::palette().color(QPalette::Window));

        // The system turns dark.
        const QPalette before = QApplication::palette();
        const auto restore = qScopeGuard([&before] { QApplication::setPalette(before); });
        QPalette dark = before;
        dark.setColor(QPalette::Window, QColor("#202020"));
        QApplication::setPalette(dark);
        QCoreApplication::processEvents();
        check(QColor("#202020"));

        panel.background.clear();
        store.setPanel(id, panel);
        QCOMPARE(baseOf(cell->body()), plain);
        QVERIFY(!mirante::framecolor::isFramed(cell->body()));
    }

    void okChangesEveryWindow()
    {
        start({});
        window->newDashboard();
        window->detach(window->current());
        auto *detached = detachedWindow();
        auto *bar = window->findChild<AppToolBar *>();
        const QColor plain = windowOf(bar);
        const QColor plainField = bar->searchField()->palette().color(QPalette::Base);
        const bool wasFilled = bar->autoFillBackground();
        choose(yellow.name());
        QCOMPARE(UiSettings::load(file()).windowColor, yellow);
        checkFrame(window.get(), yellow);
        checkFrame(detached, yellow);

        choose({});
        QVERIFY(!UiSettings::load(file()).windowColor.isValid());
        for (const QMainWindow *each : {static_cast<const QMainWindow *>(window.get()),
                                        static_cast<const QMainWindow *>(detached)}) {
            const auto *row = each->findChild<AppToolBar *>();
            QCOMPARE(windowOf(row), plain);
            QCOMPARE(row->searchField()->palette().color(QPalette::Base), plainField);
            QCOMPARE(row->autoFillBackground(), wasFilled);
            QVERIFY(!mirante::framecolor::isFramed(row->searchField()));
        }
    }

    // As when the system turns dark.
    void staysWithAnotherPalette()
    {
        const QPalette before = QApplication::palette();
        const auto restore = qScopeGuard([&before] { QApplication::setPalette(before); });
        start(navy);
        QPalette other = before;
        other.setColor(QPalette::Highlight, QColor("#22c55e"));
        QApplication::setPalette(other);
        QCoreApplication::processEvents();
        checkFrame(window.get(), navy);
        QCOMPARE(window->findChild<AppToolBar *>()->palette().color(QPalette::Highlight),
                 QColor("#22c55e"));
    }

    void offersItsColors()
    {
        UiSettings applied;
        SettingsDialog dialog({.windowColor = QColor("#123456")}, {},
                              [&applied](const UiSettings &settings, bool) {
                                  applied = settings;
                                  return QString();
                              });
        auto *chooser = dialog.findChild<mirante::ColorChooser *>("windowColor");
        QCOMPARE(chooser->color(), "#123456"); // one of the user's own
        QStringList offered;
        for (const QToolButton *button : chooser->findChildren<QToolButton *>()) {
            if (const QString color = button->property("color").toString(); !color.isEmpty())
                offered << color;
        }
        QCOMPARE(offered, mirante::framecolor::presets() + QStringList{"#123456"});
        chooser->setColor(mirante::framecolor::presets().at(3));
        dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        QCOMPARE(applied.windowColor, QColor(mirante::framecolor::presets().at(3)));
    }

    // A screen reader toggles the button, which is no click.
    void aScreenReaderCanChoose()
    {
        mirante::ColorChooser chooser;
        chooser.setColor("#123456");
        auto *none = chooser.findChild<QToolButton *>("noColor");
        QAccessibleInterface *read = QAccessible::queryAccessibleInterface(none);
        QVERIFY(read && read->actionInterface());
        read->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
        QVERIFY(none->isChecked());
        QCOMPARE(chooser.color(), QString());
    }

private:
    QString file() const { return folder->filePath("ui/config.json"); }

    void start(const QColor &color)
    {
        QVERIFY((UiSettings{.closeToTray = false, .windowColor = color}.save(file())));
        window =
            std::make_unique<MainWindow>(AppPaths(folder->path()), panels.registry, &panels.data);
        window->useTray(place.place(), keys.hotkey(), nextKeys.hotkey());
        window->start();
        QVERIFY(testing::waitForWindowExposed(window.get()));
    }

    void choose(const QString &color)
    {
        QTimer::singleShot(0, this, [this, color] {
            auto *dialog = window->findChild<SettingsDialog *>();
            QVERIFY(windowOf(dialog) == QApplication::palette().color(QPalette::Window));
            dialog->findChild<mirante::ColorChooser *>("windowColor")->setColor(color);
            dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        window->showSettings();
    }

    static void checkFrame(const QMainWindow *of, const QColor &color)
    {
        const QColor text = mirante::framecolor::textOn(color);
        const auto bars = of->findChildren<QToolBar *>(Qt::FindDirectChildrenOnly);
        QCOMPARE(bars.size(), 2);
        for (const QToolBar *bar : bars) {
            QCOMPARE(windowOf(bar), color);
            QVERIFY(bar->autoFillBackground());
            const auto buttons = bar->findChildren<QToolButton *>();
            QVERIFY(!buttons.isEmpty());
            for (const QToolButton *button : buttons) {
                if (button->isEnabledTo(of) && !qobject_cast<QLineEdit *>(button->parent()))
                    QCOMPARE(textOf(button), text);
                QVERIFY(mirante::framecolor::isFramed(button));
            }
        }
        const QPalette field = of->findChild<AppToolBar *>()->searchField()->palette();
        QCOMPARE(field.color(QPalette::Base), mirante::framecolor::fieldColor(color));
        QCOMPARE(field.color(QPalette::Text), text);
        const auto *menu = qobject_cast<const QMenuBar *>(of->menuWidget());
        QVERIFY(menu);
        QCOMPARE(windowOf(menu), color);
    }

    // In a picture of the window that the widget is in.
    static QColor at(const QImage &picture, const QWidget &widget, const QPoint &point)
    {
        const QPointF inWindow = widget.mapTo(widget.window(), point);
        return picture.pixelColor((inWindow * picture.devicePixelRatio()).toPoint());
    }

    static DetachedWindow *detachedWindow()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<DetachedWindow *>(widget))
                return window;
        }
        return nullptr;
    }

    std::unique_ptr<QTemporaryDir> folder;
    testing::RealPanels panels;
    testing::FakeTrayPlace place;
    testing::FakeHotkeys keys;
    testing::FakeHotkeys nextKeys;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(WindowColorTest)
#include "tst_windowcolor.moc"
