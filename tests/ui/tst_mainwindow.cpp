#include "FakePanels.h"
#include "RealPanels.h"
#include "mirante/dashboard/DashboardPage.h"
#include "mirante/dashboard/DashboardStore.h"
#include "mirante/dashboard/DashboardTabBar.h"
#include "mirante/dashboard/layout/CellFrame.h"
#include "mirante/dashboard/layout/DragMime.h"
#include "mirante/dashboard/layout/LayoutView.h"
#include "mirante/dashboard/layout/LockState.h"
#include "mirante/look/TabList.h"
#include "platform/core/PrivateFiles.h"
#include "platform/gui/Desktop.h"
#include "support/Wait.h"
#include "ui/Banner.h"
#include "ui/MainWindow.h"
#include "ui/UiSettings.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/dashboard/DashboardsDialog.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/dashboard/PageTabs.h"

#include <QAction>
#include <QCheckBox>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDir>
#include <QDragEnterEvent>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QToolButton>

using namespace highraven;

class MainWindowTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        panels = std::make_unique<testing::RealPanels>();
        registry = &panels->registry;
        addFakePanels(*registry);
    }

    void cleanup()
    {
        window.reset();
        panels.reset();
    }

    void titleNamesATestCopy()
    {
        start();
        QVERIFY(window->windowTitle().startsWith(QStringLiteral("High Raven")));
        QVERIFY(window->windowTitle().contains(QDir::toNativeSeparators(folder->path())));
    }

    void firstStart()
    {
        start();
        QCOMPARE(window->openTabs().size(), 1);
        const mirante::LayoutNode &layout = window->store().dashboards().front().layout;
        QCOMPARE(layout.kind, mirante::LayoutNode::Kind::Split);
        QCOMPARE(layout.children[0].panel->type, QStringLiteral("sessions"));
        // It follows the default layout.
        QVERIFY(!layout.children[0].panel->settings.contains("layout"));
        QCOMPARE(layout.children[1].titles,
                 (std::vector<QString>{"Session details", "Activity", "Hours"}));
        QCOMPARE(layout.children[1].children[0].panel->type, QStringLiteral("details"));
        QCOMPARE(layout.children[1].current, 0);
        QVERIFY(!window->locks().isUnlocked(window->current()));
        // The second start finds it.
        const QStringList ids = window->openTabs();
        start();
        QCOMPARE(window->openTabs(), ids);
        QCOMPARE(window->store().dashboards().size(), std::size_t(1));
        QVERIFY(isPrivate(folder->filePath("ui/dashboards")));
    }

    // The library of the dashboards does not know the key of our command.
    void maximizeButtonNamesItsKey()
    {
        start();
        const QString key =
            QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M).toString(QKeySequence::NativeText);
        const auto buttons = page()->findChildren<QToolButton *>("maximizeButton");
        QVERIFY(!buttons.isEmpty());
        for (const QToolButton *button : buttons)
            QVERIFY2(button->toolTip().contains(key), qPrintable(button->toolTip()));
    }

    void pagesComeAfterTheDashboards()
    {
        start();
        window->newDashboard();
        const QStringList dashboards = window->openTabs();
        window->openDashboard(dashboards.first());
        PageTabs &pages = window->pageTabs();

        QWidget *page = openPage("a", "Fix R&D");
        QCOMPARE(tabBar()->count(), 3);
        QCOMPARE(tabBar()->currentIndex(), 2);
        QCOMPARE(tabBar()->tabText(2), QStringLiteral("Fix R&&D"));
        QVERIFY(page->isVisible());
        QCOMPARE(window->current(), QString());
        QCOMPARE(window->openTabs(), dashboards);
        QVERIFY(!window->findChild<QToolButton *>("editButton")->isEnabled());
        page->setWindowTitle("Done");
        QCOMPARE(tabBar()->tabText(2), QStringLiteral("Done"));
        openPage("b", "Other");

        // A new dashboard goes left of them, and one that is dragged past them comes back.
        window->newDashboard();
        const QString third = window->current();
        QCOMPARE(tabBar()->indexOf(third), 2);
        tabBar()->moveTab(2, 4);
        QTest::mouseClick(tabBar(), Qt::LeftButton, {}, tabBar()->tabRect(0).center());
        QCOMPARE(tabBar()->indexOf(third), 2);
        QCOMPARE(pages.ids(), (QStringList{"a", "b"}));
        QCOMPARE(window->store().dashboards().size(), std::size_t(3));

        // The command closes the page without a question: the next is shown, then the one before.
        openPage("c", "Last");
        QVERIFY(pages.show("b"));
        window->findChild<QAction *>("closeTab")->trigger();
        QCOMPARE(pages.current(), QStringLiteral("c"));
        window->findChild<QAction *>("closeTab")->trigger();
        QCOMPARE(pages.current(), QStringLiteral("a"));
        // After the last one, the dashboard that was shown before.
        window->openDashboard(dashboards.first());
        QVERIFY(pages.show("a"));
        const QPointer<QWidget> gone = page;
        window->findChild<QAction *>("closeTab")->trigger();
        QCOMPARE(window->current(), dashboards.first());
        QTRY_VERIFY(!gone);
        QVERIFY(!pages.show("a"));

        // The next start has the dashboard, and no page.
        openPage("d", "Again");
        start();
        QCOMPARE(window->current(), dashboards.first());
        QVERIFY(window->pageTabs().ids().isEmpty());
    }

    void tabs()
    {
        start();
        const QString first = window->current();
        window->findChild<QToolButton *>("newDashboardButton")->click();
        const QString second = window->current();
        QVERIFY(second != first);
        QVERIFY(window->locks().isUnlocked(second)); // an empty one is there to be filled
        window->newDashboard();
        const QString third = window->current();
        QVERIFY(window->store().find(third)->name != window->store().find(second)->name);

        // Dragged to another place, which the files keep.
        tabBar()->moveTab(2, 0);
        QCOMPARE(window->openTabs(), (QStringList{third, first, second}));
        QCOMPARE(window->store().dashboards().front().id, third);

        window->store().setDetails(first, "R&D", "#4a7bd0");
        QCOMPARE(tabBar()->tabText(1), QStringLiteral("R&&D"));
        QVERIFY(!tabBar()->tabIcon(1).isNull());

        // Closing keeps the dashboard, and opening puts it back in its place.
        answerClosing(true);
        emit tabBar() -> tabCloseRequested(1);
        QCOMPARE(window->openTabs(), (QStringList{third, second}));
        QCOMPARE(window->store().dashboards().size(), std::size_t(3));
        window->openDashboard(first);
        QCOMPARE(window->openTabs(), (QStringList{third, first, second}));
        QCOMPARE(window->current(), first);

        window->closeTab(second);
        start();
        QCOMPARE(window->openTabs(), (QStringList{third, first}));
        QCOMPARE(window->current(), first);

        // None open.
        window->closeTab(third);
        window->closeTab(first);
        QCOMPARE(window->current(), QString());
        QVERIFY(window->findChild<QWidget *>("nothingOpen")->isVisible());
        start();
        QVERIFY(window->openTabs().isEmpty());
        QVERIFY(window->findChild<QWidget *>("nothingOpen")->isVisible());
    }

    // Its button is easily hit by accident.
    void asksBeforeClosing()
    {
        start();
        const QString first = window->current();
        window->newDashboard();
        const QString second = window->current();
        const QStringList both = window->openTabs();
        const auto config = [this] { return UiSettings::load(folder->filePath("ui/config.json")); };

        answerClosing(false, true);
        emit tabBar() -> tabCloseRequested(1);
        QVERIFY(asked);
        QCOMPARE(window->openTabs(), both);
        QVERIFY(config().confirmCloseTab); // a "no" turns nothing off

        // The menu asks as well.
        answerClosing(true);
        window->findChild<QAction *>("closeTab")->trigger();
        QVERIFY(asked);
        QCOMPARE(window->openTabs(), QStringList{first});

        window->openDashboard(second);
        answerClosing(true, true);
        emit tabBar() -> tabCloseRequested(1);
        QVERIFY(asked);
        QCOMPARE(window->openTabs(), QStringList{first});
        QVERIFY(!config().confirmCloseTab);

        // Not again, also after a restart.
        start();
        window->openDashboard(second);
        emit tabBar() -> tabCloseRequested(1);
        QCOMPARE(window->openTabs(), QStringList{first});
    }

    void newStandardDashboard()
    {
        start();
        const QString first = window->current();
        // A changed first one is not what the new one is made from.
        window->store().setLayout(first, mirante::LayoutNode());
        auto *add = window->findChild<QAction *>("newStandardDashboard");
        add->trigger();
        const QString second = window->current();
        QVERIFY(second != first);
        QCOMPARE(window->openTabs(), (QStringList{first, second}));
        const mirante::Dashboard made = *window->store().find(second);
        QCOMPARE(made.name, QStringLiteral("Sessions 2"));
        QCOMPARE(made.layout.kind, mirante::LayoutNode::Kind::Split);
        QCOMPARE(made.layout.children[0].panel->type, QStringLiteral("sessions"));
        QCOMPARE(made.layout.children[1].titles,
                 (std::vector<QString>{"Session details", "Activity", "Hours"}));
        QVERIFY(!window->locks().isUnlocked(second));

        // Also in the menu of the tabs, and each one has panels of its own.
        QContextMenuEvent event(QContextMenuEvent::Mouse, QPoint(5, 5),
                                tabBar()->mapToGlobal(QPoint(5, 5)));
        QApplication::sendEvent(tabBar(), &event);
        auto *menu = tabBar()->findChild<QMenu *>("dashboardTabMenu");
        QVERIFY(menu);
        for (QAction *action : menu->actions()) {
            if (action->text() == add->text())
                action->trigger();
        }
        menu->close();
        QTRY_COMPARE(window->openTabs().size(), 3);
        const mirante::Dashboard *third = window->store().find(window->current());
        QCOMPARE(third->name, QStringLiteral("Sessions 3"));
        QVERIFY(third->layout.children[0].panel->id != made.layout.children[0].panel->id);
    }

    // From the menu, from a tab's menu, from the list, and from a window of its own.
    void duplicating()
    {
        start();
        const QString first = window->current();
        const QString last = window->store().add(named("Last", panelCell("a")));
        window->openDashboard(last);
        window->openDashboard(first);
        const auto nameAt = [&](int index) {
            return window->store().find(window->openTabs().value(index))->name;
        };
        const QString name = nameAt(0);
        auto *duplicate = window->findChild<QAction *>("duplicateDashboard");
        QVERIFY(duplicate->isEnabled());
        duplicate->trigger();
        QCOMPARE(window->openTabs().size(), 3);
        QCOMPARE(window->current(), window->openTabs().at(1)); // beside the first one
        QCOMPARE(nameAt(1), name + " 2");
        QVERIFY(!window->locks().isUnlocked(window->current()));

        // Of the tab under the mouse, not the current one.
        const QPoint at = tabBar()->tabRect(2).center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, at, tabBar()->mapToGlobal(at));
        QApplication::sendEvent(tabBar(), &event);
        auto *menu = tabBar()->findChild<QMenu *>("dashboardTabMenu");
        QVERIFY(menu);
        for (QAction *action : menu->actions()) {
            if (action->text() == duplicate->text())
                action->trigger();
        }
        menu->close();
        QTRY_COMPARE(window->openTabs().size(), 4);
        QCOMPARE(nameAt(3), QStringLiteral("Last 2"));

        testing::onDialogShown(
            [](QWidget *widget) { return qobject_cast<DashboardsDialog *>(widget) != nullptr; },
            [](QWidget *widget) {
                auto *list = qobject_cast<DashboardsDialog *>(widget);
                QVERIFY(list);
                list->findChild<QListWidget *>()->setCurrentRow(3);
                list->findChild<QPushButton *>("duplicateButton")->click();
            });
        window->showDashboards();
        QCOMPARE(window->openTabs().size(), 5);
        QCOMPARE(nameAt(4), QStringLiteral("Last 3"));

        window->detach(last);
        QVERIFY(detachedWindow());
        detachedWindow()->findChild<QAction *>("duplicateDashboard")->trigger();
        QCOMPARE(window->detached(), QStringList{last});
        QCOMPARE(window->store().find(window->current())->name, QStringLiteral("Last 4"));
    }

    void editing()
    {
        start();
        const QString id = window->current();
        auto *buttons = window->findChild<QWidget *>("editBar");
        auto *undo = window->findChild<QToolButton *>("undoButton");
        QVERIFY(!buttons->isVisible());
        window->activateWindow();
        QVERIFY(testing::waitForWindowActive(window.get()));
        QTest::keyClick(window.get(), Qt::Key_F2);
        QVERIFY(window->locks().isUnlocked(id));
        QVERIFY(buttons->isVisible());
        QVERIFY(page()->view()->editMode());
        QVERIFY(!undo->isEnabled());

        const auto count = [&] {
            return mirante::layout::cellPaths(*window->store().layout(id)).size();
        };
        const std::size_t before = count();
        // The Add Panel button lists the types; a click adds one.
        window->findChild<QToolButton *>("addPanelButton")->click();
        auto *popup = window->findChild<QWidget *>("panelTypePopup");
        QVERIFY(popup && popup->isVisible());
        popup->findChild<QAbstractButton *>("panelType_alpha")->click();
        QCOMPARE(count(), before + 1);
        QVERIFY(undo->isEnabled());
        QTest::keySequence(window.get(), QKeySequence::Undo);
        QCOMPARE(count(), before);
        QVERIFY(window->findChild<QToolButton *>("redoButton")->isEnabled());

        // Undo is part of editing.
        QTest::keySequence(window.get(), QKeySequence::Redo);
        QTest::keyClick(window.get(), Qt::Key_F2);
        QVERIFY(!window->locks().isUnlocked(id));
        QTest::keySequence(window.get(), QKeySequence::Undo);
        QCOMPARE(count(), before + 1);
        // Locked again at the next start.
        window->locks().setUnlocked(id, true);
        start();
        QVERIFY(!window->locks().isUnlocked(id));
    }

    // Going to another dashboard ends it, whichever was being edited.
    void editingEndsWithTheDashboard()
    {
        start();
        const QString first = window->current();
        auto *bar = window->findChild<QWidget *>("editBar");
        window->locks().setUnlocked(first, true);
        QVERIFY(bar->isVisible());
        window->newDashboard(); // is there to be filled
        const QString second = window->current();
        QVERIFY(window->locks().isUnlocked(second) && !window->locks().isUnlocked(first));
        QVERIFY(bar->isVisible());
        window->openDashboard(first);
        QVERIFY(!window->locks().isUnlocked(second) && !window->locks().isUnlocked(first));
        QVERIFY(!bar->isVisible());
        window->openDashboard(second);
        QVERIFY(!window->locks().isUnlocked(second));

        window->detach(second);
        const QString third = window->store().add(named("Third", panelCell("c")));
        window->locks().setUnlocked(second, true);
        window->openDashboard(third);
        QVERIFY(!window->locks().isUnlocked(second));
    }

    // Over the tab of another one, which is locked, and dropped there. The events are sent, as the
    // offscreen platform has no drags with the mouse.
    void draggingToAnotherDashboard()
    {
        start();
        const QString to = window->store().add(named("To", panelCell("t")));
        const QString from =
            window->store().add(named("From", splitOf({panelCell("a"), panelCell("b")})));
        window->openDashboard(to);
        window->openDashboard(from);
        window->locks().setUnlocked(from, true);
        const mirante::LayoutNode *dragged =
            mirante::layout::nodeAt(*window->store().layout(from), {0});
        QVERIFY(dragged && dragged->panel);
        const QString panel = dragged->panel->id;
        const std::unique_ptr<QMimeData> mime =
            mirante::dragMimeData({QString(), mirante::DragSource{from, {0}, panel}});
        const auto send = [&mime]<typename Event>(QWidget *widget, const QPoint &at, Event *) {
            Event event(at, Qt::MoveAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(widget, &event);
        };

        const QPoint tab = tabBar()->tabRect(tabBar()->indexOf(to)).center();
        send(tabBar(), tab, static_cast<QDragEnterEvent *>(nullptr));
        send(tabBar(), tab, static_cast<QDragMoveEvent *>(nullptr));
        QTRY_COMPARE(window->current(), to);
        QVERIFY(!window->locks().isUnlocked(to));

        mirante::LayoutView *view = page()->view();
        QTRY_VERIFY(view->isVisible());
        const QPoint middle = view->rect().center();
        send(view, middle, static_cast<QDragEnterEvent *>(nullptr));
        QVERIFY(window->locks().isUnlocked(to) && !window->locks().isUnlocked(from));
        send(view, middle, static_cast<QDragMoveEvent *>(nullptr));
        send(view, middle, static_cast<QDropEvent *>(nullptr));
        QTRY_VERIFY(mirante::layout::findPanel(*window->store().layout(to), panel));
        QVERIFY(!mirante::layout::findPanel(*window->store().layout(from), panel));
    }

    void detach()
    {
        start();
        const QString id = window->store().add(named("Beside", panelCell("a")));
        window->openDashboard(id);
        const QPointer<QWidget> panel = panelOf(page());
        window->detach(id);
        QCOMPARE(window->detached(), QStringList{id});
        QVERIFY(!window->openTabs().contains(id));
        DetachedWindow *other = detachedWindow();
        QVERIFY(other && other->isVisible());
        QVERIFY(other->windowTitle().startsWith(QStringLiteral("Beside")));
        QVERIFY(panel && panel->window() == other); // moved, not made again
        window->store().setDetails(id, "Renamed", {});
        QVERIFY(other->windowTitle().startsWith(QStringLiteral("Renamed")));
        // Opening it raises its window, with no tab.
        window->openDashboard(id);
        QCOMPARE(window->detached(), QStringList{id});
        QVERIFY(!window->openTabs().contains(id));
        // Its lock and keys are its own.
        other->findChild<QToolButton *>("editButton")->click();
        QVERIFY(window->locks().isUnlocked(id));
        QVERIFY(!window->locks().isUnlocked(window->current()));
        QVERIFY(other->findChild<QWidget *>("editBar")->isVisible());
        QVERIFY(!window->findChild<QWidget *>("editBar")->isVisible());
        window->findChild<QToolButton *>("editButton")->click(); // one at a time
        QVERIFY(!window->locks().isUnlocked(id));
        QVERIFY(window->locks().isUnlocked(window->current()));
        QVERIFY(!other->findChild<QWidget *>("editBar")->isVisible());
        window->findChild<QPushButton *>("doneEditingButton")->click();
        QVERIFY(!window->locks().isUnlocked(window->current()));

        // It comes back with the next start.
        other->resize(700, 500);
        start();
        QCOMPARE(window->detached(), QStringList{id});
        other = detachedWindow();
        QCOMPARE(other->size(), QSize(700, 500));

        // Closing it puts the dashboard back.
        const QPointer<DetachedWindow> guard(other);
        other->close();
        QCOMPARE(window->detached(), QStringList());
        QCOMPARE(window->current(), id);
        QVERIFY(panelOf(page())->isVisible());
        QTRY_VERIFY(!guard);
    }

    // Each window has its own, which it keeps. What has no window of its own goes with any of them.
    void stayingOnTop()
    {
        if (!desktop::canStayOnTop())
            QSKIP("This desktop does not let a program do that");
        start();
        const QString id = window->store().add(named("Beside", panelCell("a")));
        window->detach(id);
        DetachedWindow *other = detachedWindow();
        const auto pin = [](const QWidget *of) {
            return of->findChild<QAction *>("stayOnTop", Qt::FindDirectChildrenOnly);
        };
        QVERIFY(pin(window.get()) && pin(other));
        QVERIFY(!desktop::staysOnTop(window.get()) && !desktop::staysOnTop(other));

        QWidget details;
        details.show();
        auto dialog = std::make_unique<QDialog>(window.get());
        dialog->show();
        pin(other)->trigger();
        QVERIFY(desktop::staysOnTop(other) && !desktop::staysOnTop(window.get()));
        QVERIFY(desktop::staysOnTop(&details));      // it would be under the other one
        QVERIFY(!desktop::staysOnTop(dialog.get())); // it is over its own window anyway
        pin(window.get())->trigger();
        QVERIFY(desktop::staysOnTop(dialog.get()));
        QWidget later;
        later.show();
        QVERIFY(desktop::staysOnTop(&later));

        // With the next start, and with the next time that it is detached.
        dialog.reset();
        start();
        other = detachedWindow();
        QVERIFY(pin(window.get())->isChecked() && desktop::staysOnTop(window.get()));
        QVERIFY(pin(other)->isChecked() && desktop::staysOnTop(other));
        window->putBack(id);
        window->detach(id);
        other = detachedWindow();
        QVERIFY(pin(other)->isChecked() && desktop::staysOnTop(other));

        pin(window.get())->trigger();
        QVERIFY(!desktop::staysOnTop(window.get()) && desktop::staysOnTop(&details));
        // While the one on top is hidden, nothing has to be over it.
        other->hide();
        QVERIFY(!desktop::staysOnTop(&details));
        other->show();
        QVERIFY(desktop::staysOnTop(&details));
        pin(other)->trigger();
        QVERIFY(!desktop::staysOnTop(other) && !desktop::staysOnTop(&details));
    }

    void deleting()
    {
        start();
        const QString first = window->current();
        const QString beside = window->store().add(named("Beside", panelCell("a")));
        const QString closed = window->store().add(named("Closed", panelCell("b")));
        window->detach(beside);

        bool hasAskedToDelete = false;
        testing::onDialogShown(
            [](QWidget *widget) { return qobject_cast<DashboardsDialog *>(widget) != nullptr; },
            [&](QWidget *widget) {
                auto *list = qobject_cast<DashboardsDialog *>(widget);
                QVERIFY(list);
                auto *items = list->findChild<QListWidget *>();
                QCOMPARE(items->count(), 3);
                QCOMPARE(items->item(1)->text(), QStringLiteral("Beside"));
                QCOMPARE(items->item(2)->text(), QStringLiteral("Closed (closed)"));
                bool answer = false;
                list->setConfirm([&](const QString &) {
                    hasAskedToDelete = true;
                    return answer;
                });
                auto *remove = list->findChild<QPushButton *>("deleteButton");
                items->setCurrentRow(1);
                remove->click();
                QVERIFY(hasAskedToDelete);
                QCOMPARE(items->count(), 3);
                answer = true;
                remove->click(); // closes its window
                QCOMPARE(items->count(), 2);
                QCOMPARE(items->currentItem()->text(), QStringLiteral("Closed (closed)"));
                items->setCurrentRow(0);
                remove->click(); // closes its tab
                QCOMPARE(items->count(), 1);
                list->findChild<QPushButton *>("openButton")->click();
            });
        window->showDashboards();
        QVERIFY(hasAskedToDelete);
        QVERIFY(window->detached().isEmpty());
        QCOMPARE(window->openTabs(), QStringList{closed});
        QVERIFY(!window->store().find(first));
        QTRY_VERIFY(!detachedWindow());
    }

    // From the menu, with the default selected. It counts the panels of every dashboard: in a tab,
    // closed, and in a window of its own, but not those of another kind.
    void sessionLayouts()
    {
        start();
        QVERIFY(!window->findChild<QAction *>("sessionLayouts")); // needs data
        window->close();
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), *registry, &panels->data);
        window->start(); // with a list
        const auto listWith = [](const QString &id, const QString &layout) {
            mirante::LayoutNode cell = panelCell(id, "sessions");
            cell.panel->settings.insert("layout", layout);
            return cell;
        };
        window->store().add(
            named("Closed", splitOf({listWith("a", "calm"), listWith("b", "gone")})));
        window->detach(
            window->store().add(named("Beside", splitOf({listWith("c", "calm"), panelCell("d")}))));
        QStringList seen;
        testing::onDialogShown(QStringLiteral("sessionLayoutsDialog"), [&](QWidget *dialog) {
            auto *layouts = dialog->findChild<QListWidget *>("layoutList");
            const auto *use = dialog->findChild<QLabel *>("layoutUse");
            seen << layouts->currentItem()->text() << use->text();
            layouts->setCurrentItem(layouts->findItems("Calm", Qt::MatchExactly).first());
            seen << use->text();
            dialog->close();
        });
        window->findChild<QAction *>("sessionLayouts")->trigger();
        QCOMPARE(seen.size(), 3);
        QCOMPARE(seen[0], "Full (default)");
        QVERIFY2(seen[1].startsWith("2 panels") && seen[2].startsWith("2 panels"),
                 qPrintable(seen.join('\n')));
    }

    void exportAndImport()
    {
        start();
        const QString id = window->current();
        const QString file = folder->filePath("mine.json");
        QString error;
        QVERIFY2(dashboardfiles::write(window->store(), &panels->data.layouts(), id, file, &error),
                 qPrintable(error));
        const QString copy =
            dashboardfiles::read(window->store(), &panels->data.layouts(), file, &error);
        QVERIFY2(!copy.isEmpty(), qPrintable(error));
        QVERIFY(copy != id);
        QCOMPARE(window->store().find(copy)->name, window->store().find(id)->name);
        QVERIFY(dashboardfiles::read(window->store(), &panels->data.layouts(),
                                     folder->filePath("none"), &error)
                    .isEmpty());
        QVERIFY(!error.isEmpty());
        QFile large(folder->filePath("large.json"));
        QVERIFY(large.open(QIODevice::WriteOnly) && large.resize(16 * 1024 * 1024 + 1));
        large.close();
        QVERIFY(
            dashboardfiles::read(window->store(), &panels->data.layouts(), large.fileName(), &error)
                .isEmpty());
        QVERIFY2(error.contains("too large"), qPrintable(error));
    }

    void aTabOffersTheNumberOfItsSessions()
    {
        start();
        mirante::LayoutView *view = page()->view();
        emit view->tabMenuRequested({1}, 0, QPoint());
        auto *menu = page()->findChild<QMenu *>("layoutMenu");
        QVERIFY(menu);
        QCOMPARE(menu->actions().size(), 1);
        QCOMPARE(menu->actions().front()->text(), QStringLiteral("Show Session Count"));
        menu->close();
    }

    // Its old keys do nothing, and stay (docs/design.md, "Settings of earlier versions").
    void opensADashboardOfAnEarlierVersion()
    {
        QVERIFY(QDir(folder->path()).mkpath("ui/dashboards"));
        QFile old(folder->filePath("ui/dashboards/old.json"));
        QVERIFY(old.open(QIODevice::WriteOnly));
        old.write("{\"version\":1,\"id\":\"old\",\"name\":\"Old\","
                  "\"filter\":{\"state\":{\"include\":[\"error\"]}},"
                  "\"layout\":{\"type\":\"cell\",\"panel\":{\"id\":\"p\",\"type\":\"sessions\","
                  "\"settings\":{\"details_beside\":true}}}}");
        old.close();
        start();
        QCOMPARE(window->openTabs(), QStringList{"old"});
        const mirante::Dashboard *found = window->store().find("old");
        QVERIFY(found);
        QCOMPARE(found->filter,
                 (QJsonObject{{"state", QJsonObject{{"include", QJsonArray{"error"}}}}}));
        QCOMPARE(found->layout.kind, mirante::LayoutNode::Kind::Cell);
        QCOMPARE(found->layout.panel->settings, (QJsonObject{{"details_beside", true}}));
    }

    // The way to another dashboard for a panel that is dragged.
    void holdingOverATabOpensIt()
    {
        start();
        const QString first = window->current();
        window->newDashboard();
        const std::unique_ptr<QMimeData> mime = mirante::dragMimeData({"alpha", std::nullopt});
        const QPoint at = tabBar()->tabRect(0).center();
        QDragEnterEvent enter(at, Qt::CopyAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar(), &enter);
        QVERIFY(enter.isAccepted());
        QDragMoveEvent move(at, Qt::CopyAction, mime.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar(), &move);
        QVERIFY(!move.isAccepted()); // nothing drops on the tab itself
        QVERIFY(window->current() != first);
        QTRY_COMPARE(window->current(), first);

        // A file is none of its business.
        const QMimeData file;
        QDragEnterEvent other(at, Qt::CopyAction, &file, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar(), &other);
        QVERIFY(!other.isAccepted());
    }

    // Losing what the windows look like shows every dashboard, and loses none.
    void withoutState()
    {
        start();
        window->newDashboard();
        window->closeTab(window->current());
        const std::size_t count = window->store().dashboards().size();
        window->close();
        window.reset();
        QVERIFY(QFile::remove(folder->filePath("ui/state.json")));
        start();
        QCOMPARE(std::size_t(window->openTabs().size()), count);
    }

    void saysWhatItCouldNotRead()
    {
        QVERIFY(QDir(folder->path()).mkpath("ui/dashboards"));
        QFile bad(folder->filePath("ui/dashboards/bad.json"));
        QVERIFY(bad.open(QIODevice::WriteOnly));
        bad.write("not json");
        bad.close();
        start();
        QVERIFY(window->findChild<Banner *>()->isVisible());
        QCOMPARE(window->openTabs().size(), 1);
        QVERIFY(bad.exists());
    }

    // The tabs and the buttons stay reachable.
    void narrow()
    {
        start();
        for (int i = 0; i < 6; ++i)
            window->newDashboard();
        window->resize(1, 1);               // as small as it goes
        QTRY_VERIFY(window->width() < 700); // the test fonts are wide
        auto *lock = window->findChild<QToolButton *>("editButton");
        QTRY_VERIFY(lock->isVisible() &&
                    window->rect().contains(lock->mapTo(window.get(), lock->rect().center())));
        QVERIFY(tabBar()->isVisible());
        auto *list = window->findChild<mirante::TabList *>();
        QTRY_VERIFY(list->isVisible() &&
                    window->rect().contains(list->mapTo(window.get(), list->rect().center())));
    }

private:
    // The question whether to close a tab, which exec() waits for.
    void answerClosing(bool yes, bool never = false)
    {
        asked = false;
        testing::onDialogShown(
            QStringLiteral("confirmCloseTab"), [this, yes, never](QWidget *widget) {
                auto *box = qobject_cast<QMessageBox *>(widget);
                QVERIFY(box);
                asked = true;
                box->checkBox()->setChecked(never);
                for (QAbstractButton *button : box->buttons()) {
                    if ((box->buttonRole(button) == QMessageBox::AcceptRole) == yes) {
                        button->click();
                        return;
                    }
                }
            });
    }

    // The tabs of pages, as those of sessions are (docs/design.md, "The page in a tab").
    QWidget *openPage(const QString &id, const QString &title) const
    {
        auto *page = new QWidget;
        page->setWindowTitle(title);
        window->pageTabs().open(id, page);
        return page;
    }

    // Ends the window that is there, as quitting does, and starts it again.
    void start()
    {
        if (window)
            window->close();
        window.reset();
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), *registry);
        window->start();
        QVERIFY(testing::waitForWindowExposed(window.get()));
    }
    static mirante::Dashboard named(const QString &name, const mirante::LayoutNode &layout)
    {
        mirante::Dashboard dashboard;
        dashboard.name = name;
        dashboard.layout = layout;
        return dashboard;
    }
    mirante::DashboardTabBar *tabBar() const
    {
        return window->findChild<mirante::DashboardTabBar *>();
    }
    mirante::DashboardPage *page() const
    {
        for (mirante::DashboardPage *page : window->findChildren<mirante::DashboardPage *>()) {
            if (page->isVisible())
                return page;
        }
        return nullptr;
    }
    static QWidget *panelOf(const mirante::DashboardPage *page)
    {
        return qobject_cast<mirante::CellFrame *>(page->view()->cellAt({}))->body();
    }
    static DetachedWindow *detachedWindow()
    {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            if (auto *window = qobject_cast<DetachedWindow *>(widget); window && window->page())
                return window;
        }
        return nullptr;
    }

    bool asked = false;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<testing::RealPanels> panels;
    mirante::PanelRegistry *registry = nullptr;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(MainWindowTest)
#include "tst_mainwindow.moc"
