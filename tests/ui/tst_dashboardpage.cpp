// One dashboard on screen: its panels live as long as they are shown, whatever is edited.
#include "FakePanels.h"
#include "dashboard/DashboardDisplay.h"
#include "dashboard/DashboardPage.h"
#include "dashboard/DashboardStore.h"
#include "dashboard/LayoutEditor.h"
#include "dashboard/PanelTypeList.h"
#include "dashboard/layout/CellFrame.h"
#include "dashboard/layout/LayoutView.h"
#include "dashboard/layout/LockState.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "ui/dashboard/SessionDashboardRules.h"

#include <QApplication>
#include <QColor>
#include <QDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

using namespace highraven;

class DashboardPageTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        registry = std::make_unique<PanelRegistry>();
        addFakePanels(*registry);
        store = std::make_unique<DashboardStore>(folder->path(), sessionDashboardRules(),
                                                 ensurePrivateFolder);
        editor = std::make_unique<LayoutEditor>(*store, *registry, "Show Count");
        locks = std::make_unique<LockState>();
        display = std::make_unique<DashboardDisplay>();
    }

    void cleanup()
    {
        page.reset();
        editor.reset();
        locks.reset();
        display.reset();
        store.reset();
    }

    // The trap of the design: a change of a filter must not make the panel again.
    void aFilterDoesNotRebuildThePanel()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        FakePanel *a = panel({0});
        FakePanel *b = panel({1});
        FakePanel::made = 0;
        const int timesSet = a->timesSet;

        a->choose("running");
        QCOMPARE(layout::findPanel(tree(), "a")->settings.value("filter").toString(),
                 QStringLiteral("running"));
        QCOMPARE(FakePanel::made, 0);
        QCOMPARE(panel({0}), a);
        QCOMPARE(a->timesSet, timesSet);          // not told of its own change
        QCOMPARE(frame({0})->title(), QString()); // nothing stands in for a title
        QVERIFY(!store->canUndo(id));

        // Changed elsewhere, it is told.
        Panel changed = *layout::findPanel(tree(), "a");
        changed.settings.insert("filter", "idle");
        store->setPanel(id, changed);
        QCOMPARE(a->timesSet, timesSet + 1);
        QCOMPARE(a->settings().value("filter").toString(), QStringLiteral("idle"));

        QVERIFY(!frame({0})->color().isValid());
        emit a->lookChanged({"Mine", "#ec4899"});
        QCOMPARE(frame({0})->title(), QStringLiteral("Mine"));
        QCOMPARE(frame({0})->color(), QColor("#ec4899"));
        QCOMPARE(a->look(), (PanelLook{"Mine", "#ec4899"}));
        emit a->lookChanged({"Mine", "#ec4899", false, "#2c3b57"});
        QCOMPARE(layout::findPanel(tree(), "a")->background, QStringLiteral("#2c3b57"));
        QCOMPARE(a->look()->background, QStringLiteral("#2c3b57"));
        QCOMPARE(a->palette().color(QPalette::Base), QColor("#2c3b57"));
        QCOMPARE(a->palette().color(QPalette::Text), QColor(Qt::white));
        emit a->lookChanged({"Mine", "#ec4899"});
        QCOMPARE(a->palette().color(QPalette::Base), QApplication::palette().color(QPalette::Base));
        QCOMPARE(FakePanel::made, 0); // the same panel, with a new header
        QVERIFY(!store->canUndo(id)); // not an edit of the layout

        // An edit of the layout moves the panels, and makes only the new one.
        editor->cellCommand(id, {0}, LayoutEditor::CellCommand::Duplicate);
        QCOMPARE(FakePanel::made, 1);
        QCOMPARE(panel({0}), a);
        QCOMPARE(panel({2}), b);
    }

    // Each panel is told of the dashboard's filter, also a new one, and no panel is made again or
    // changes what it saves. The filter is kept in the dashboard's file.
    void filterOfTheDashboard()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        FakePanel *a = panel({0});
        QVERIFY(a->ofDashboard.isEmpty());
        FakePanel::made = 0;
        const QJsonObject filter{{"project", QJsonObject{{"include", QJsonArray{"shop"}}}},
                                 {"later", 1}};
        store->setFilter(id, filter);
        QCOMPARE(a->ofDashboard, filter);
        QCOMPARE(panel({1})->ofDashboard, filter);
        QCOMPARE(panel({0}), a);
        QCOMPARE(FakePanel::made, 0);
        QVERIFY(a->settings().isEmpty());
        QVERIFY(!store->canUndo(id));

        editor->cellCommand(id, {0}, LayoutEditor::CellCommand::Duplicate);
        QCOMPARE(panel({1})->ofDashboard, filter);

        QVERIFY(store->flush());
        DashboardStore next(folder->path(), sessionDashboardRules(), ensurePrivateFolder);
        next.load();
        QCOMPARE(next.find(id)->filter, filter);
        next.setFilter(id, {});
        QVERIFY(!dashboardToJson(*next.find(id)).contains("filter"));
    }

    // Every panel gets the quick filters as they are, also a new one, and saves nothing of them.
    // The switches for the title bars leave the panels' own settings alone.
    void whatHoldsForEveryDashboard()
    {
        const QJsonObject first{{"later", 1}};
        display->setQuickFilter(first);
        show(splitOf({panelCell("a"), panelCell("b")}));
        QCOMPARE(panel({0})->ofToolbar, first);
        const QJsonObject second{{"project", QJsonObject{{"include", QJsonArray{"shop"}}}}};
        display->setQuickFilter(second);
        QCOMPARE(panel({0})->ofToolbar, second);
        QCOMPARE(panel({1})->ofToolbar, second);
        QVERIFY(panel({0})->ofDashboard.isEmpty() && panel({0})->settings().isEmpty());

        QVERIFY(!frame({0})->isHeaderHidden());
        display->setHidesTitleBars(true);
        QVERIFY(frame({0})->isHeaderHidden() && frame({1})->isHeaderHidden());
        QVERIFY(!layout::findPanel(tree(), "a")->hidesHeader);
        display->setHidesTitleBars(false);
        QVERIFY(!frame({0})->isHeaderHidden());
    }

    // For a dashboard that is closed and opened again, and for the next start.
    void aChangeIsSaved()
    {
        show(panelCell("a"));
        panel({})->choose("running");
        page = std::make_unique<DashboardPage>(
            DashboardServices{*store, *registry, *editor, *locks, *display}, id);
        QCOMPARE(panel({})->settings().value("filter").toString(), QStringLiteral("running"));

        page.reset();
        QVERIFY(store->flush());
        DashboardStore next(folder->path(), sessionDashboardRules(), ensurePrivateFolder);
        next.load();
        const Panel *loaded = layout::findPanel(*next.layout(id), "a");
        QVERIFY(loaded);
        QCOMPARE(loaded->settings.value("filter").toString(), QStringLiteral("running"));
    }

    void counts()
    {
        show(panelCell("a"));
        panel({})->count("3 running");
        QCOMPARE(frame({})->counts(), QStringLiteral("3 running"));
    }

    void emptyCell()
    {
        show(LayoutNode());
        auto *body = qobject_cast<QStackedWidget *>(frame({})->body());
        QVERIFY(body);
        QCOMPARE(body->currentIndex(), 0);
        // Locked, it offers to edit.
        body->findChild<QPushButton *>("editLayoutButton")->click();
        QTRY_VERIFY(locks->isUnlocked(id));
        QCOMPARE(body->currentIndex(), 1);

        auto *list = body->findChild<PanelTypeList *>();
        QCOMPARE(list->findChildren<QAbstractButton *>().size(), 2);
        list->findChild<QAbstractButton *>("panelType_beta")->click();
        QTRY_VERIFY(tree().panel);
        QCOMPARE(tree().panel->type, QStringLiteral("beta"));
        QVERIFY(panel({}));
        QVERIFY(store->canUndo(id));
    }

    // Where the Add Panel button puts one.
    void addPanel()
    {
        show(splitOf({panelCell("a"), LayoutNode(), LayoutNode()}));
        frame({2})->setFocus();
        page->addPanel("beta");
        QVERIFY(layout::nodeAt(tree(), {2})->panel); // the empty cell with the focus
        page->addPanel("beta");
        QVERIFY(layout::nodeAt(tree(), {1})->panel); // another empty one

        // No empty cell: beside the largest one, along its longer side.
        store->setLayout(id, splitOf({panelCell("a"), panelCell("b")}));
        page->view()->setTree(layout::setSizes(tree(), {}, {3, 1}));
        QTRY_VERIFY(frame({0})->width() > frame({1})->width());
        page->addPanel("beta");
        const LayoutNode now = tree();
        QCOMPARE(now.children.size(), std::size_t(3));
        QCOMPARE(now.children[1].panel->type, QStringLiteral("beta"));

        store->setLayout(id, splitOf({panelCell("a"), panelCell("b"), panelCell("c"),
                                      panelCell("d"), panelCell("e")}));
        QTRY_VERIFY(frame({0})->height() > frame({0})->width());
        page->addPanel("beta");
        QCOMPARE(layout::cellPaths(tree()).size(), std::size_t(6));
        QCOMPARE(tree().children.size(), std::size_t(5)); // below one of them
    }

    void unknownPanel()
    {
        LayoutNode cell = panelCell("u", "future");
        cell.panel->settings = {{"deep", 1}};
        cell.panel->title = "Later";
        show(cell);
        QCOMPARE(frame({})->title(), QStringLiteral("Later"));
        QCOMPARE(tree().panel->settings, cell.panel->settings);
        editThePanel({}, "Still here");
        QCOMPARE(frame({})->title(), QStringLiteral("Still here"));
        QCOMPARE(tree().panel->settings, cell.panel->settings);
    }

    // Edit Panel in the cell's menu, on a locked dashboard too.
    void editPanel()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        editThePanel({1}, "Mine");
        QCOMPARE(layout::findPanel(tree(), "b")->title, QStringLiteral("Mine"));
        QCOMPARE(frame({1})->title(), QStringLiteral("Mine"));
        editThePanel({1}, "");
        QCOMPARE(frame({1})->title(), QString());
        QVERIFY(layout::findPanel(tree(), "a")->title.isEmpty());
    }

    // From the menu, on a locked dashboard too, and back the same way.
    void hideTheTitleBar()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        FakePanel *a = panel({0});
        const auto choose = [this](const QString &text) {
            emit page->view()->cellMenuRequested({0}, QPoint());
            auto *action = page->findChild<QAction *>("hidesHeader");
            QVERIFY(action);
            QCOMPARE(action->text(), text);
            action->trigger();
            QTRY_COMPARE(layout::findPanel(tree(), "a")->hidesHeader,
                         text == QStringLiteral("Hide Title Bar"));
            for (QMenu *menu : page->findChildren<QMenu *>("layoutMenu"))
                delete menu;
        };
        const auto header = [this](int cell) {
            return frame({cell})->findChild<QWidget *>("cellHeader");
        };
        choose("Hide Title Bar");
        QVERIFY(frame({0})->isHeaderHidden());
        QVERIFY(!header(0)->isVisible());
        QVERIFY(header(1)->isVisible());
        QCOMPARE(panel({0}), a);
        QVERIFY(a->look()->hidesHeader);

        // It is there while the panel is maximized, and while the layout is edited.
        auto *hidden = header(0);
        page->toggleMaximized(frame({0}));
        QVERIFY(hidden->isVisible());
        page->toggleMaximized();
        QVERIFY(!header(0)->isVisible());
        locks->setUnlocked(id, true);
        QVERIFY(header(0)->isVisible());
        locks->setUnlocked(id, false);
        QVERIFY(!header(0)->isVisible());

        choose("Show Title Bar");
        QVERIFY(header(0)->isVisible());
    }

    void maximize()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        FakePanel *a = panel({0});
        FakePanel *b = panel({1});
        QSignalSpy spy(page.get(), &DashboardPage::maximizedChanged);

        frame({0})->findChild<QToolButton *>("maximizeButton")->click();
        QVERIFY(page->isCellMaximized());
        QCOMPARE(spy.count(), 1);
        QTRY_VERIFY(a->width() > page->width() * 3 / 4);
        QVERIFY(!b->isVisible());
        // Its filter still works.
        a->choose("x");
        QCOMPARE(layout::findPanel(tree(), "a")->settings.value("filter").toString(),
                 QStringLiteral("x"));
        QVERIFY(page->isCellMaximized());

        page->toggleMaximized();
        QVERIFY(!page->isCellMaximized());
        QVERIFY(b->isVisible());
        QCOMPARE(panel({0}), a);
        QTRY_VERIFY(a->width() < page->width() * 3 / 4);

        // Editing shows the whole layout.
        page->toggleMaximized(frame({1}));
        QVERIFY(page->isCellMaximized());
        locks->setUnlocked(id, true);
        QVERIFY(!page->isCellMaximized());

        // An edit that takes the panel away while it is maximized.
        page->toggleMaximized(frame({0}));
        const QPointer<FakePanel> guard(a);
        editor->cellCommand(id, {0}, LayoutEditor::CellCommand::RemoveCell);
        QVERIFY(!page->isCellMaximized());
        QTRY_VERIFY(!guard);
        QVERIFY(b->isVisible());
    }

    void focusMarksTheCell()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        page->activateWindow();
        QVERIFY(testing::waitForWindowActive(page.get()));
        frame({1})->setFocus();
        QTRY_VERIFY(frame({1})->isCellFocused());
        QVERIFY(!frame({0})->isCellFocused());
        QVERIFY(page->canMaximize());
        // One cell is not marked.
        editor->cellCommand(id, {0}, LayoutEditor::CellCommand::RemoveCell);
        QVERIFY(!frame({})->isCellFocused());
        QVERIFY(page->canMaximize());
    }

    // It may move to another window, or go, at any time.
    void goesWhileMaximized()
    {
        show(splitOf({panelCell("a"), panelCell("b")}));
        const QPointer<FakePanel> a(panel({0}));
        page->toggleMaximized(frame({0}));
        page.reset();
        QVERIFY(!a);
    }

private:
    void editThePanel(const NodePath &path, const QString &title)
    {
        emit page->view()->cellMenuRequested(path, QPoint());
        auto *edit = page->findChild<QAction *>("editPanel");
        QVERIFY(edit);
        bool done = false;
        testing::onDialogShown(
            [](QWidget *widget) { return qobject_cast<QDialog *>(widget) != nullptr; },
            [&](QWidget *widget) {
                auto *dialog = qobject_cast<QDialog *>(widget);
                dialog->findChild<QLineEdit *>("panelTitle")->setText(title);
                done = true;
                dialog->accept();
            });
        edit->trigger();
        QTRY_VERIFY(done);
        for (QMenu *menu : page->findChildren<QMenu *>("layoutMenu"))
            delete menu;
    }

    void show(const LayoutNode &layout)
    {
        Dashboard dashboard;
        dashboard.name = "Work";
        dashboard.layout = layout;
        id = store->add(dashboard);
        page = std::make_unique<DashboardPage>(
            DashboardServices{*store, *registry, *editor, *locks, *display}, id);
        page->resize(900, 600);
        page->show();
        QVERIFY(testing::waitForWindowExposed(page.get()));
    }
    LayoutNode tree() const { return *store->layout(id); }
    CellFrame *frame(const NodePath &path) const
    {
        return qobject_cast<CellFrame *>(page->view()->cellAt(path));
    }
    FakePanel *panel(const NodePath &path) const
    {
        return dynamic_cast<FakePanel *>(frame(path)->body());
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<PanelRegistry> registry;
    std::unique_ptr<DashboardStore> store;
    std::unique_ptr<LayoutEditor> editor;
    std::unique_ptr<LockState> locks;
    std::unique_ptr<DashboardDisplay> display;
    std::unique_ptr<DashboardPage> page;
    QString id;
};

QTEST_MAIN(DashboardPageTest)
#include "tst_dashboardpage.moc"
