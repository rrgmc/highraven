// A click on a notification: to the session's row in a list, wherever one has it, and to its
// details window when none does.
#include "LivePanels.h"
#include "samples/SampleSessions.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardPage.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/DetachedWindow.h"
#include "ui/data/SessionListModel.h"
#include "ui/layout/LayoutView.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QJsonArray>
#include <QTemporaryDir>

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
        live = std::make_unique<LivePanels>();
        folder = std::make_unique<QTemporaryDir>();
        shop = std::make_unique<Script>("shop");
        site = std::make_unique<Script>("site", "example/site");
        live->board().apply({shop->start(live->now() - 9min), site->start(live->now() - 5min)});
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), live->panels.registry,
                                              &live->data());
        window->start();
        QVERIFY(live->connect());
        live->panels.windows.setSelectInList(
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
        live->panels.windows.show(shop->key());
        QCOMPARE(window->current(), other); // not the other one that has it too
        QCOMPARE(selected(), shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
        Q_UNUSED(id)
    }

    void inAnotherTab()
    {
        const QString id = add({cell("a", only("example/shop"))});
        window->openDashboard(add({cell("b", only("example/site"))}));
        live->panels.windows.show(shop->key());
        QCOMPARE(window->current(), id);
        QCOMPARE(selected(), shop->key());
    }

    void inAWindowOfItsOwn()
    {
        const QString id = add({cell("a", only("example/shop"))});
        const QString current = add({cell("b", only("example/site"))});
        window->openDashboard(current);
        window->detach(id);
        live->panels.windows.show(shop->key());
        QCOMPARE(window->current(), current);
        QCOMPARE(window->detached(), QStringList{id});
        auto *list = qobject_cast<DetachedWindow *>(windowNamed("detachedWindow"))
                         ->findChild<RowListView *>("sessionList");
        QCOMPARE(list->currentIndex().data().toString(),
                 list->model()->index(1, 0).data().toString());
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
        live->panels.windows.show(shop->key());
        QCOMPARE(selected(), shop->key());
        QTRY_VERIFY(list()->isVisible());
    }

    void noListHasIt()
    {
        const QString current = add({cell("a", only("example/site"))});
        live->panels.windows.show(shop->key());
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
        live->panels.windows.show(shop->key());
        QCOMPARE(page()->findChild<SessionSide *>("sessionSide")->session(), shop->key());
    }

    // The click can start the program, which does not have the sessions yet.
    void beforeTheSessionsAreThere()
    {
        add({cell("a")});
        window.reset(); // which saves it
        live.reset();
        live = std::make_unique<LivePanels>();
        live->board().apply({shop->start(live->now() - 9min)});
        window = std::make_unique<MainWindow>(AppPaths(folder->path()), live->panels.registry,
                                              &live->data());
        window->start();
        SessionWindows &windows = live->panels.windows;
        const auto select = [this](const QString &id) { return window->selectSession(id); };
        windows.setSelectInList(select);
        windows.show(shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
        QVERIFY(live->connect());
        QTRY_COMPARE(selected(), shop->key());
        QVERIFY(!windowNamed("sessionDetails"));
    }

    // Nothing answers: its window says so.
    void withoutACollector()
    {
        RealPanels alone;
        SessionWindows windows(alone.data);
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
    // The session of the row that is selected in the current dashboard.
    QString selected() const
    {
        const auto *model = qobject_cast<SessionListModel *>(list()->model());
        const SessionRow *row = model ? model->at(list()->currentIndex()) : nullptr;
        return row && row->session ? row->session->session.id : QString();
    }

    std::unique_ptr<LivePanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<Script> shop;
    std::unique_ptr<Script> site;
    std::unique_ptr<MainWindow> window;
};

QTEST_MAIN(SelectSessionTest)
#include "tst_selectsession.moc"

#include <chrono>
