// A click on a notification: to the session's row in a list of the dashboards in sight, and to its
// details window when none of them has it.
#include "InMemoryPanels.h"
#include "samples/SampleSessions.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardPage.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/data/ActivityModel.h"
#include "ui/data/SessionListModel.h"
#include "ui/layout/LayoutView.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QJsonArray>
#include <QTemporaryDir>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class SelectSessionTest : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase() { QApplication::setStyle(new AppStyle); }

    void init()
    {
        live = std::make_unique<InMemoryPanels>();
        folder = std::make_unique<QTemporaryDir>();
        shop = std::make_unique<Script>("shop");
        site = std::make_unique<Script>("site", "example/site");
        live->board().apply({shop->start(live->now() - 9min), site->start(live->now() - 5min)});
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), live->registry,
                                              &live->data());
        window->start();
        QVERIFY(live->connect());
        live->windows.setSelectInList(
            [this](const QString &id) { return window->selectSession(id); });
        window->closeTab(window->current()); // each test has its own dashboards
    }

    void cleanup()
    {
        window.reset();
        live.reset();
    }

    void inTheCurrentDashboard()
    {
        const QString id = add({cell("a", only("example/shop"))});
        const QString other = add({cell("b")});
        window->openDashboard(other);
        live->windows.show(shop->key());
        QCOMPARE(window->current(), other); // not the other one that has it too
        QCOMPARE(selected(), shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
        Q_UNUSED(id)
    }

    // The dashboard that the user sees stays, and the details window opens.
    void inAnotherTab()
    {
        add({cell("a", only("example/shop"))});
        const QString current = add({cell("b", only("example/site"))});
        live->windows.show(shop->key());
        QCOMPARE(window->current(), current);
        const auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), shop->key());
    }

    void inAWindowOfItsOwn()
    {
        const QString id = add({cell("a", only("example/shop"))});
        const QString current = add({cell("b", only("example/site"))});
        window->openDashboard(current);
        window->detach(id);
        live->windows.show(shop->key());
        QCOMPARE(window->current(), current);
        QCOMPARE(window->detached(), QStringList{id});
        auto *list = qobject_cast<DetachedWindow *>(windowNamed("detachedWindow"))
                         ->findChild<RowListView *>("sessionList");
        QCOMPARE(list->currentIndex().data().toString(),
                 list->model()->index(1, 0).data().toString());
    }

    // The user works in a dashboard with a window of its own, and both have the session.
    void inTheActiveWindow()
    {
        const QString id = add({cell("a")});
        window->openDashboard(add({cell("b")}));
        window->detach(id);
        auto *detached = qobject_cast<DetachedWindow *>(windowNamed("detachedWindow"));
        detached->activateWindow();
        QVERIFY(waitForWindowActive(detached));
        live->windows.show(shop->key());
        QVERIFY(detached->findChild<RowListView *>("sessionList")->currentIndex().isValid());
        QVERIFY(!list()->currentIndex().isValid());
        QCOMPARE(QApplication::activeWindow(), detached);
    }

    // A list of ended sessions in this dashboard, behind a tab and beside another panel.
    void endedInTheCurrentDashboard()
    {
        live->board().apply({shop->turn(live->now() - 3min), shop->turnEnd(live->now() - 2min),
                             shop->end(live->now() - 1min)});
        window->openDashboard(add(withEndedBehind()));
        live->windows.show(shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
        QTRY_VERIFY(isSelectedInSight(shop->key()));
    }

    // The dashboard in front lets no ended session in, and another tab does.
    void endedInAnotherTab()
    {
        live->board().apply({shop->turn(live->now() - 3min), shop->turnEnd(live->now() - 2min),
                             shop->end(live->now() - 1min)});
        add(withEndedBehind());
        const QString current = add({cell("a", state("exclude"))});
        live->windows.show(shop->key());
        QCOMPARE(window->current(), current);
        const auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), shop->key());
        QVERIFY(details->isVisible());
    }

    // A double click on a line of these panels does as a click on a notification.
    void fromAPanel_data()
    {
        QTest::addColumn<QString>("type");
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("isListed");
        QTest::newRow("activity") << "activity" << "activityList" << true;
        QTest::newRow("notifications") << "notifications" << "notificationList" << true;
        QTest::newRow("activity, not listed") << "activity" << "activityList" << false;
    }
    void fromAPanel()
    {
        QFETCH(QString, type);
        QFETCH(QString, name);
        QFETCH(bool, isListed);
        live->board().apply({shop->ask(live->now() - 3min, "Merge?")});
        live->board().tick();
        LayoutNode split;
        split.kind = LayoutNode::Kind::Split;
        split.children = {cell("a", only(isListed ? "example/shop" : "example/site")),
                          cell("b", {}, type)};
        split.sizes = {0.5, 0.5};
        const QString current = add(split);
        auto *feed = page()->findChild<RowListView *>(name);
        QVERIFY(feed);
        const auto *model = qobject_cast<ActivityModel *>(feed->model());
        int row = -1;
        const auto find = [&] {
            for (int i = 0; i < model->rowCount(); ++i) {
                if (!model->at(i)->isDay() && model->at(i)->entry.sessionId == shop->key())
                    row = i;
            }
            return row >= 0;
        };
        QTRY_VERIFY(find());
        const QModelIndex index = model->index(row, 0);
        feed->scrollTo(index);
        QTest::mouseDClick(feed->viewport(), Qt::LeftButton, Qt::NoModifier,
                           feed->visualRect(index).center());
        QCOMPARE(window->current(), current);
        QCOMPARE(isSelectedInSight(shop->key()), isListed);
        QCOMPARE(windowNamed("sessionDetails") != nullptr, !isListed);
    }

    // Behind another tab of the dashboard, in a group that is closed.
    void hiddenAndClosed()
    {
        QJsonObject closed{{"collapsed", QJsonArray{"project=example/shop"}}};
        LayoutNode tabs;
        tabs.kind = LayoutNode::Kind::Tabs;
        tabs.children = {cell("a", {}, "activity"), cell("b", closed)};
        tabs.titles = {"One", "Two"};
        window->openDashboard(add(tabs));
        live->windows.show(shop->key());
        QCOMPARE(selected(), shop->key());
        QTRY_VERIFY(list()->isVisible());
    }

    void noListHasIt()
    {
        const QString current = add({cell("a", only("example/site"))});
        live->windows.show(shop->key());
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), shop->key());
        QCOMPARE(window->current(), current);
        details->close();
    }

    // A list that shows the details beside it shows them now.
    void withTheDetailsBeside()
    {
        window->openDashboard(add({cell("a", {{"details_beside", true}})}));
        live->windows.show(shop->key());
        QCOMPARE(page()->findChild<SessionSide *>("sessionSide")->session(), shop->key());
    }

    // The click can start the program, which does not have the sessions yet.
    void beforeTheSessionsAreThere()
    {
        add({cell("a")});
        window.reset(); // which saves it
        live.reset();
        live = std::make_unique<InMemoryPanels>();
        live->board().apply({shop->start(live->now() - 9min)});
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), live->registry,
                                              &live->data());
        window->start();
        SessionWindows &windows = live->windows;
        const auto select = [this](const QString &id) { return window->selectSession(id); };
        windows.setSelectInList(select);
        windows.show(shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
        QVERIFY(live->connect());
        QCOMPARE(selected(), shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
    }

    // Nothing answers: its window says so.
    void withoutACollector()
    {
        InMemoryPanels alone;
        SessionWindows windows(alone.data());
        windows.setSelectInList([](const QString &) { return false; }, 1ms);
        windows.show(shop->key());
        QTRY_VERIFY(windowNamed("sessionDetails"));
        windowNamed("sessionDetails")->close();
    }

private:
    static QJsonObject only(const QString &project)
    {
        return {
            {"filter", QJsonObject{{"project", QJsonObject{{"include", QJsonArray{project}}}}}}};
    }
    static QJsonObject state(const QString &how)
    {
        return {{"filter", QJsonObject{{"state", QJsonObject{{how, QJsonArray{"ended"}}}}}}};
    }
    static LayoutNode withEndedBehind()
    {
        LayoutNode split;
        split.kind = LayoutNode::Kind::Split;
        split.children = {cell("feed", {}, "activity"), cell("ended", state("include"))};
        split.sizes = {0.5, 0.5};
        LayoutNode tabs;
        tabs.kind = LayoutNode::Kind::Tabs;
        tabs.children = {cell("hours", {}, "hours"), split};
        tabs.titles = {"One", "Two"};
        LayoutNode all;
        all.kind = LayoutNode::Kind::Split;
        all.children = {cell("open", state("exclude")), tabs};
        all.sizes = {0.5, 0.5};
        return all;
    }
    static LayoutNode cell(const QString &id, const QJsonObject &settings = {},
                           const QString &type = "sessions")
    {
        LayoutNode node;
        Panel panel;
        panel.id = id;
        panel.type = type;
        panel.settings = settings;
        node.panel = panel;
        return node;
    }
    QString add(const LayoutNode &layout)
    {
        Dashboard dashboard;
        dashboard.name = "Work";
        dashboard.layout = layout;
        const QString id = window->store().add(dashboard);
        window->openDashboard(id);
        return id;
    }
    DashboardPage *page() const
    {
        for (DashboardPage *page : window->findChildren<DashboardPage *>()) {
            if (page->isVisible())
                return page;
        }
        return nullptr;
    }
    RowListView *list() const { return page()->findChild<RowListView *>("sessionList"); }
    // Whether a list in sight in the current dashboard has this session selected.
    bool isSelectedInSight(const QString &session) const
    {
        return std::ranges::any_of(
            page()->findChildren<RowListView *>("sessionList"), [&](const RowListView *view) {
                const auto *model = qobject_cast<SessionListModel *>(view->model());
                const SessionRow *row = model ? model->at(view->currentIndex()) : nullptr;
                return view->isVisible() && row && row->session &&
                       row->session->session.id == session;
            });
    }
    // The session of the row that is selected in the current dashboard.
    QString selected() const
    {
        const auto *model = qobject_cast<SessionListModel *>(list()->model());
        const SessionRow *row = model ? model->at(list()->currentIndex()) : nullptr;
        return row && row->session ? row->session->session.id : QString();
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<Script> shop;
    std::unique_ptr<Script> site;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(SelectSessionTest)
#include "tst_selectsession.moc"

#include <chrono>
