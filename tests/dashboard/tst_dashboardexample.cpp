// The app in examples/dashboard: its panels, its window, and what it finds again after a restart.
#include "ExampleDashboards.h"
#include "ExampleWindow.h"
#include "ListPanel.h"
#include "NotePanel.h"
#include "dashboard/DashboardTabBar.h"
#include "dashboard/EditBar.h"
#include "dashboard/layout/CellFrame.h"
#include "dashboard/layout/LayoutView.h"
#include "dashboard/layout/TabCount.h"
#include "support/Wait.h"

#include <QAbstractButton>
#include <QContextMenuEvent>
#include <QJsonArray>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QTemporaryDir>

using namespace highraven;
using example::ExampleDashboards;
using example::ExampleWindow;
using example::ListPanel;
using example::NotePanel;

class DashboardExampleTest : public QObject
{
    Q_OBJECT

private slots:
    void init() { folder = std::make_unique<QTemporaryDir>(); }

    void cleanup()
    {
        stop();
        folder.reset();
    }

    // A panel of each type, changed by hand, saved, and read by another store.
    void savesAndReads()
    {
        start();
        QCOMPARE(store().dashboards().size(), std::size_t(1)); // the first start makes one
        page()->addPanel("note");
        page()->addPanel("list");
        writeNote("Buy <b>milk</b>");
        addEntry("Milk");
        addEntry("Bread");
        removeEntry("First entry");
        QVERIFY(store().flush());

        ExampleDashboards again(path());
        const DashboardStore &read = again.services().store;
        QVERIFY(read.unreadable().isEmpty());
        QCOMPARE(read.dashboards().size(), std::size_t(1));
        QCOMPARE(dashboardToJson(read.dashboards().front()),
                 dashboardToJson(store().dashboards().front()));
        QCOMPARE(settingsOf(read, "note"), (QJsonObject{{"text", "Buy <b>milk</b>"}}));
        QCOMPARE(settingsOf(read, "list"), (QJsonObject{{"entries", QJsonArray{"Milk", "Bread"}}}));
    }

    // After a restart the window has both panels, and the count of the list on its tab.
    void showsThemAgain()
    {
        start();
        LayoutNode tabs;
        tabs.kind = LayoutNode::Kind::Tabs;
        tabs.children = {cell("note", {{"text", "<i>Hello</i>"}, {"later", 1}}),
                         cell("list", {{"entries", QJsonArray{"Milk", "Bread"}}})};
        tabs.titles = {"Note", "List"};
        store().setLayout(id(), tabs);
        QCOMPARE(TabCount::at(tabBar(), 1), 0); // off at first
        // The command of the tab's menu, with the text that the app gave.
        emit page() -> view()->tabMenuRequested({}, 1, page()->mapToGlobal(QPoint(5, 5)));
        QVERIFY(trigger(page()->view()->findChild<QMenu *>("layoutMenu"), "Show Entry Count"));
        QTRY_COMPARE(TabCount::at(tabBar(), 1), 2);

        stop(); // writes what is left
        start();
        QCOMPARE(panel<NotePanel>()->findChild<QPlainTextEdit *>()->toPlainText(),
                 QStringLiteral("<i>Hello</i>")); // as it is, not as HTML
        QCOMPARE(panel<ListPanel>()->findChild<QListWidget *>()->count(), 2);
        QTRY_COMPARE(TabCount::at(tabBar(), 1), 2);

        // Going to an item opens its tab.
        QVERIFY(!page()->hasItem("Eggs"));
        QVERIFY(page()->hasItem("Bread"));
        page()->showItem("Bread");
        QCOMPARE(tabBar()->currentIndex(), 1);
        addEntry("Eggs");
        QTRY_COMPARE(TabCount::at(tabBar(), 1), 3);
        auto *frame = qobject_cast<CellFrame *>(page()->view()->cellAt({1}));
        QVERIFY(frame);
        QCOMPARE(frame->counts(), QStringLiteral("3 entries"));

        // A key that this version does not know stays.
        writeNote("Changed");
        QCOMPARE(settingsOf(store(), "note"), (QJsonObject{{"text", "Changed"}, {"later", 1}}));
    }

    // With the buttons of the window.
    void addsAndLocks()
    {
        start();
        QVERIFY(window->findChild<EditBar *>()->isVisible()); // a new dashboard can be filled
        button("newDashboard")->click();
        QCOMPARE(dashboardTabs()->count(), 2);
        QCOMPARE(dashboardTabs()->currentIndex(), 1);
        button("addPanel")->click();
        auto *popup = window->findChild<QWidget *>("panelTypePopup");
        QVERIFY(popup);
        popup->findChild<QAbstractButton *>("panelType_list")->click();
        QTRY_VERIFY(panel<ListPanel>());

        button("editLayout")->click();
        QVERIFY(!services().locks.isUnlocked(id()));
        QVERIFY(!window->findChild<EditBar *>()->isVisible());
        QVERIFY(!page()->view()->editMode());
        button("editLayout")->click();
        QVERIFY(page()->view()->editMode());
        dashboardTabs()->setCurrentIndex(0); // which ends editing
        QVERIFY(!window->findChild<EditBar *>()->isVisible());

        stop();
        start();
        QCOMPARE(dashboardTabs()->count(), 2);
    }

    // The menu of a tab has what this app can do, and nothing that only another one can.
    void menuOfATab()
    {
        start();
        page()->addPanel("note");
        writeNote("Same");
        const QPoint at = dashboardTabs()->tabRect(0).center();
        QContextMenuEvent event(QContextMenuEvent::Mouse, at, dashboardTabs()->mapToGlobal(at));
        QApplication::sendEvent(dashboardTabs(), &event);
        auto *menu = dashboardTabs()->findChild<QMenu *>("dashboardTabMenu");
        QVERIFY(menu);
        QStringList commands;
        for (const QAction *action : menu->actions()) {
            if (!action->isSeparator())
                commands << action->text();
        }
        QCOMPARE(commands,
                 (QStringList{"New Dashboard", "Edit Dashboard...", "Duplicate Dashboard"}));

        const QString first = id();
        QVERIFY(trigger(menu, "Duplicate Dashboard"));
        QTRY_COMPARE(dashboardTabs()->count(), 2);
        QCOMPARE(dashboardTabs()->currentIndex(), 1);
        QVERIFY(id() != first);
        QCOMPARE(settingsOf(store(), "note"), (QJsonObject{{"text", "Same"}}));
        QVERIFY(store().layout(id())->panel->id != store().layout(first)->panel->id);
    }

private:
    QString path() const { return folder->filePath("dashboards"); }

    void start()
    {
        dashboards = std::make_unique<ExampleDashboards>(path());
        window = std::make_unique<ExampleWindow>(*dashboards);
        window->show();
        QVERIFY(testing::waitForWindowExposed(window.get()));
    }
    void stop()
    {
        window.reset();
        dashboards.reset();
    }

    DashboardServices services() const { return dashboards->services(); }
    DashboardStore &store() const { return services().store; }
    DashboardTabBar *dashboardTabs() const { return window->findChild<DashboardTabBar *>(); }
    QString id() const { return dashboardTabs()->dashboardAt(dashboardTabs()->currentIndex()); }
    QAbstractButton *button(const QString &name) const
    {
        return window->findChild<QAbstractButton *>(name);
    }
    DashboardPage *page() const
    {
        const auto pages = window->findChildren<DashboardPage *>();
        for (DashboardPage *shown : pages) {
            if (shown->dashboard() == id())
                return shown;
        }
        return nullptr;
    }
    template <typename Widget>
    Widget *panel() const
    {
        return page()->findChild<Widget *>();
    }
    // Of the one tab group.
    QTabBar *tabBar() const { return page()->findChild<QTabWidget *>()->tabBar(); }

    static LayoutNode cell(const QString &type, const QJsonObject &settings)
    {
        LayoutNode node;
        node.panel = Panel{newId(), type, QString(), settings};
        return node;
    }
    // Of the first panel of that type in the last dashboard.
    static QJsonObject settingsOf(const DashboardStore &store, const QString &type)
    {
        std::optional<QJsonObject> found;
        layout::forEachPanel(store.dashboards().back().layout, [&](const Panel &each) {
            if (!found && each.type == type)
                found = each.settings;
        });
        return found.value_or(QJsonObject());
    }

    static bool trigger(QMenu *menu, const QString &text)
    {
        const auto actions = menu ? menu->actions() : QList<QAction *>();
        for (QAction *action : actions) {
            if (action->text() != text)
                continue;
            action->trigger();
            menu->close();
            return true;
        }
        return false;
    }

    void writeNote(const QString &text) const
    {
        auto *edit = panel<NotePanel>()->findChild<QPlainTextEdit *>();
        edit->selectAll();
        QTest::keyClicks(edit, text);
    }
    void addEntry(const QString &text) const
    {
        auto *field = panel<ListPanel>()->findChild<QLineEdit *>();
        QTest::keyClicks(field, text);
        QTest::keyClick(field, Qt::Key_Return);
    }
    void removeEntry(const QString &text) const
    {
        page()->showItem(text);
        button("removeEntry")->click();
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<ExampleDashboards> dashboards;
    std::unique_ptr<ExampleWindow> window;
};

QTEST_MAIN(DashboardExampleTest)
#include "tst_dashboardexample.moc"
