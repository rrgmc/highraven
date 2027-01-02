// The groups of the session list in tabs, one at a time.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/rows/GroupTabBar.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionColumns.h"

#include <QDropEvent>
#include <QJsonArray>
#include <QMimeData>
#include <QSignalSpy>
#include <QToolButton>

#include <algorithm>
#include <chrono>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class ListTabsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void theFirstLevelMakesThem()
    {
        begin();
        QVERIFY(!list()->isVisible() && bar()->isVisible());
        QCOMPARE(tabs(), (QStringList{"shop", "site"}));
        QCOMPARE(shown(), (QStringList{"First", "Second"})); // the heading is the tab
        QCOMPARE(front()->width(), columns()->width());
        QCOMPARE(bar()->tabRect(0).left(), 0);
        QCOMPARE(bar()->accessibleTabName(0), QStringLiteral("example/shop, 2 sessions"));
        QVERIFY(bar()->tabToolTip(0).contains("1 needs input"));
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        clickTab(1);
        QCOMPARE(shown(), QStringList{"Third"});

        // A further level has headings in them, which close and open as ever.
        begin(
            {{"group", QJsonArray{"project", "status"}}, {"group_tab", "project=example%2Fshop"}});
        QCOMPARE(shown(), (QStringList{"Needs you", "First", "Working", "Second"}));
        clickRow("Needs you");
        QCOMPARE(shown(), (QStringList{"Needs you", "Working", "Second"}));
        // Other groups begin with the first one.
        clickTab(1);
        begin({{"group", QJsonArray{"status"}}});
        QCOMPARE(bar()->currentIndex(), 0);
        // Without groups there is the list.
        begin({{"group", QJsonArray()}});
        QVERIFY(list()->isVisible() && !bar()->isVisible());
        begin({{"group_view", "columns"}});
        QVERIFY(columns()->isVisible() && !bar()->isVisible());
        QCOMPARE(columns()->viewport()->y(), 0);
    }

    // A group that is closed in the list has its sessions in its tab, and is closed in the list
    // again.
    void aClosedGroup()
    {
        const QJsonArray closed{"project=example%2Fshop"};
        begin({{"collapsed", closed}});
        QCOMPARE(shown(), (QStringList{"First", "Second"}));
        QCOMPARE(panel->settings().value("collapsed").toArray(), closed);

        QMenu ofTab;
        sessions()->fillMenu(&ofTab, indexOf(list(), "shop"));
        QVERIFY(!actionOf(ofTab, "Collapse") && !actionOf(ofTab, "Expand"));
        QVERIFY(!actionOf(ofTab, "Collapse All Groups")); // there are only the tabs
        QVERIFY(actionOf(ofTab, "Pin to the Left"));

        begin({{"group", QJsonArray{"project", "status"}}});
        QMenu menu;
        sessions()->fillMenu(&menu, {});
        actionOf(menu, "Collapse All Groups")->trigger();
        QCOMPARE(shown(), (QStringList{"Needs you", "Working"}));
    }

    void theChosenOneIsSaved()
    {
        begin();
        QVERIFY(!panel->settings().contains("group_tab"));
        QSignalSpy saved(panel.get(), &mirante::PanelWidget::settingsChanged);
        clickTab(1);
        QCOMPARE(saved.size(), 1);
        const QJsonObject settings = panel->settings();
        QCOMPARE(settings.value("group_view"), QJsonValue("tabs"));
        QCOMPARE(settings.value("group_tab"), QJsonValue("project=example%2Fsite"));
        panel = live->make("sessions", settings); // as after a restart
        show();
        QCOMPARE(shown(), QStringList{"Third"});
    }

    // Its tab comes back to the front with its group, unless the user chose another meanwhile.
    void aChosenGroupThatGoes()
    {
        live->board().apply({three->turn(live->now())});
        begin({{"group", QJsonArray{"status"}}, {"group_tab", "status=needs_you"}});
        QCOMPARE(shown(), QStringList{"First"});
        QSignalSpy saved(panel.get(), &mirante::PanelWidget::settingsChanged);
        live->board().apply({one->turn(live->now())});
        QCOMPARE(tabs(), QStringList{"Working"});
        QCOMPARE(shown().size(), 3);
        live->board().apply({two->question(live->now(), "Which?")});
        QCOMPARE(tabs(), (QStringList{"Needs you", "Working"}));
        QCOMPARE(shown(), QStringList{"Second"});
        QVERIFY(saved.isEmpty()); // the user did nothing

        live->board().apply({two->turn(live->now() + 1s)});
        QCOMPARE(tabs(), QStringList{"Working"});
        clickRow("Third");
        QCOMPARE(selected(), QStringList{"Third"});
        QCOMPARE(saved.size(), 1);
        live->board().apply({two->question(live->now() + 2s, "Which?")});
        QCOMPARE(bar()->currentIndex(), 1);
        QVERIFY(shown().contains("Third"));

        // Without any group there is no tab.
        begin({{"filter", QJsonObject{{"project", QJsonObject{{"include", QJsonArray{"no"}}}}}}});
        QVERIFY(!bar()->isVisible());
        begin();
        QCOMPARE(tabs().size(), 2);
    }

    // What the user looks at stays, also when the selected session goes to another tab.
    void aSessionThatMoves()
    {
        live->board().apply({three->turn(live->now())});
        begin({{"group", QJsonArray{"status"}}, {"group_tab", "status=working"}});
        clickRow("Second");
        live->board().apply({two->ask(live->now(), "May I?")});
        QCOMPARE(shown(), QStringList{"Third"});
        QCOMPARE(selected(), QStringList{"Second"});
        QCOMPARE(sessions()->selectedSession(), two->key());
        QVERIFY(front()->hasFocus());
        // The keys go on from here.
        QTest::keyClick(front(), Qt::Key_Down);
        QCOMPARE(selected(), QStringList{"Third"});
        QTest::keyClick(front(), Qt::Key_Left);
        QCOMPARE(bar()->currentIndex(), 0);
    }

    // Nothing is selected out of sight by what is done in another tab.
    void selecting()
    {
        begin();
        clickRow("First");
        clickRow("Second", Qt::ControlModifier);
        QCOMPARE(selected(), (QStringList{"First", "Second"}));
        QVERIFY(front()->hasFocus());
        clickTab(1);
        QCOMPARE(selected(), (QStringList{"First", "Second"})); // looking changes nothing
        QVERIFY(front()->hasFocus());
        clickRow("Third", Qt::ControlModifier);
        QCOMPARE(selected(), QStringList{"Third"});
        clickTab(0);
        clickRow("Second", Qt::ShiftModifier);
        QCOMPARE(selected(), QStringList{"Second"});
        clickRow("First", Qt::ShiftModifier);
        QCOMPARE(selected(), (QStringList{"First", "Second"}));
        clickTab(1);
        QTest::keySequence(front(), QKeySequence::SelectAll);
        QCOMPARE(selected(), QStringList{"Third"});
    }

    void theKeys()
    {
        begin();
        clickRow("Second");
        QTest::keyClick(front(), Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(bar()->currentIndex(), 0);
        QTest::keyClick(front(), Qt::Key_Right);
        QCOMPARE(bar()->currentIndex(), 1);
        QCOMPARE(selected(), QStringList{"Third"});
        QVERIFY(front()->hasFocus());
        QCOMPARE(panel->settings().value("group_tab"), QJsonValue("project=example%2Fsite"));
        QTest::keyClick(front(), Qt::Key_Right); // the last one
        QCOMPARE(selected(), QStringList{"Third"});
        QTest::keyClick(front(), Qt::Key_Left);
        QCOMPARE(bar()->currentIndex(), 0);

        // The first row is no heading that stays.
        QTest::keyClick(front(), Qt::Key_Home);
        QCOMPARE(selected(), QStringList{"First"});
        QVERIFY(front()->visualRect(indexOf(front(), "Second")).top() >=
                front()->visualRect(indexOf(front(), "First")).bottom());
        // On the tabs, the keys only go from one to the next.
        bar()->setFocus();
        QTest::keyClick(bar(), Qt::Key_Right);
        QCOMPARE(shown(), QStringList{"Third"});
        QVERIFY(bar()->hasFocus());
        QCOMPARE(selected(), QStringList{"First"});
    }

    // A notification goes to the tab of its session, and that is saved.
    void showingASession()
    {
        begin();
        QSignalSpy saved(panel.get(), &mirante::PanelWidget::settingsChanged);
        sessions()->showItem(three->key());
        QCOMPARE(shown(), QStringList{"Third"});
        QCOMPARE(selected(), QStringList{"Third"});
        QVERIFY(front()->hasFocus());
        QCOMPARE(saved.size(), 1);
        // From the list, the tab of the selected one comes to the front.
        begin({{"group_view", "list"}});
        list()->setCurrentIndex(indexOf(list(), "Third"));
        begin();
        QCOMPARE(shown(), QStringList{"Third"});
    }

    void dragging()
    {
        const Category work = live->board().addCategory("Work", {});
        live->board().setSessionCategory(three->key(), work.id);
        begin({{"group", QJsonArray{"category"}}, {"group_tab", "category="}});
        QCOMPARE(tabs(), (QStringList{"Work", "Uncategorized"}));
        QCOMPARE(shown(), (QStringList{"First", "Second"}));
        std::unique_ptr<QMimeData> mime(front()->model()->mimeData({indexOf(front(), "First")}));
        QVERIFY(!drop(*mime, 1)); // where it is already
        QVERIFY(drop(*mime, 0));
        QCOMPARE(session(*one).category.id, work.id);
        QCOMPARE(shown(), QStringList{"Second"}); // still the same tab

        begin();
        mime.reset(front()->model()->mimeData({indexOf(front(), "First")}));
        QVERIFY(!drop(*mime, 1));
    }

    // Unlike other tabs: the parts of the heading, and its color.
    void howTheyLook()
    {
        begin({{"group_colouring", "one"}, {"group_colour", "#ff0000"}});
        const auto edgeOf = [this](int tab) {
            const QRect rect = bar()->tabRect(tab);
            return bar()->grab().toImage().pixelColor(rect.left() + 3, rect.top() + 1);
        };
        QCOMPARE(edgeOf(0), QColor("#ff0000"));
        QVERIFY(edgeOf(1).red() > edgeOf(1).blue() && edgeOf(1) != QColor("#ff0000"));
        begin();
        QCOMPARE(edgeOf(0).red(), edgeOf(0).blue());
        // The badge makes its tab wider.
        const int width = bar()->tabRect(1).width();
        live->board().apply({three->question(live->now(), "Which?")});
        QVERIFY(bar()->tabRect(1).width() > width);
    }

    void moreThanFit()
    {
        begin();
        auto *all = panel->findChild<QToolButton *>("tabList");
        QVERIFY(all && !all->isVisible());
        QList<Event> events;
        for (int i = 0; i < 12; ++i)
            events << Script(QStringLiteral("p%1").arg(i), QStringLiteral("more/p%1").arg(i))
                          .start(live->now());
        live->board().apply(events);
        QCOMPARE(tabs().size(), 14);
        QTRY_VERIFY(all->isVisible());
        QTRY_COMPARE(bar()->width() + all->width(), columns()->width());
        sessions()->showItem("claude:p9");
        const QRect tab = bar()->tabRect(bar()->currentIndex());
        QVERIFY(tab.left() >= 0 && tab.right() < bar()->width());
    }

private:
    void begin(QJsonObject settings = {})
    {
        if (!settings.contains("group_view"))
            settings.insert("group_view", "tabs");
        if (panel) {
            panel->setSettings(settings);
            return;
        }
        start(settings);
        panel->activateWindow();
        QVERIFY(waitForWindowActive(panel.get()));
    }

    SessionColumns *columns() const { return panel->findChild<SessionColumns *>(); }
    GroupTabBar *bar() const { return panel->findChild<GroupTabBar *>(); }
    QStringList tabs() const
    {
        QStringList texts;
        for (int i = 0; i < bar()->count(); ++i)
            texts << bar()->tabText(i);
        return texts;
    }
    // The only one that shows.
    SessionColumnView *front() const
    {
        SessionColumnView *found = nullptr;
        for (SessionColumnView *view : columns()->columns()) {
            if (view->isHidden())
                continue;
            if (found)
                return nullptr;
            found = view;
        }
        return found;
    }
    QStringList shown() const
    {
        QStringList texts;
        for (int row = 0; row < front()->model()->rowCount(); ++row)
            texts << front()->model()->index(row, 0).data().toString();
        return texts;
    }
    QStringList selected() const
    {
        QModelIndexList rows = list()->selectionModel()->selectedIndexes();
        std::ranges::sort(rows, {}, &QModelIndex::row);
        QStringList texts;
        for (const QModelIndex &index : std::as_const(rows))
            texts << index.data().toString();
        return texts;
    }
    void clickTab(int tab) const
    {
        QTest::mouseClick(bar(), Qt::LeftButton, {}, bar()->tabRect(tab).center());
    }
    void clickRow(const QString &title, Qt::KeyboardModifiers modifiers = {}) const
    {
        QTest::mouseClick(front()->viewport(), Qt::LeftButton, modifiers, middleOf(front(), title));
    }
    bool drop(const QMimeData &mime, int tab) const
    {
        const QPoint at = bar()->tabRect(tab).center();
        QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar(), &enter);
        QDragMoveEvent move(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar(), &move);
        if (!move.isAccepted()) {
            QDragLeaveEvent leave;
            QApplication::sendEvent(bar(), &leave);
            return false;
        }
        QDropEvent dropped(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(bar(), &dropped);
        return dropped.isAccepted();
    }
};

QTEST_MAIN(ListTabsTest)
#include "tst_listtabs.moc"
