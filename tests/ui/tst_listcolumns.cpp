// The groups of the session list side by side, each in a column of its own.
#include "InMemorySessionPanelFixture.h"
#include "support/VirtualTime.h"
#include "ui/rows/RowDelegate.h"
#include "ui/rows/SessionColumnView.h"
#include "ui/rows/SessionColumns.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QDropEvent>
#include <QJsonArray>
#include <QLineEdit>
#include <QMimeData>
#include <QScrollBar>
#include <QSignalSpy>

#include <algorithm>
#include <chrono>
#include <vector>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class ListColumnsTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

public:
    static void initMain() { VirtualTime::installForGui(); }

private slots:
    void theFirstLevelMakesThem()
    {
        begin();
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop", "First", "Second"},
                                              {"example/site", "Third"}}));
        QVERIFY(!list()->isVisible());
        QVERIFY(column("Third")->x() > column("First")->x());
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        QCOMPARE(column("First")->accessibleName(), QStringLiteral("example/shop, 2 sessions"));
        // They share the room, less the line between them.
        QCOMPARE(column("First")->width() + 1 + column("Third")->width(), columns()->width());

        // A further level has headings in them.
        begin({{"group", QJsonArray{"project", "state"}}});
        QCOMPARE(shown().first(),
                 (QStringList{"example/shop", "Needs input", "First", "Working", "Second"}));
        // Any level can make them, and the filter counts as ever.
        begin({{"group", QJsonArray{"state"}}, {"filter", only("project", "example/shop")}});
        QCOMPARE(shown(), (QList<QStringList>{{"Needs input", "First"}, {"Working", "Second"}}));
        // Without groups there is the list.
        begin({{"group", QJsonArray()}});
        QVERIFY(list()->isVisible() && !columns()->isVisible());
        QVERIFY(shown().isEmpty());
    }

    void theOrderAndThePinnedOnes()
    {
        begin({{"order", "title"}, {"reversed", true}, {"needs_input_first", false}});
        QCOMPARE(shown().first(), (QStringList{"example/shop", "Second", "First"}));
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        QMenu menu;
        sessions()->fillMenu(&menu, indexOf(list(), "example/site"));
        actionOf(menu, "Pin to the Left")->trigger();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(shown().first(), (QStringList{"example/site", "Third"}));
        QVERIFY(column("Third")->x() < column("First")->x());
        // In one list it goes to the top.
        begin({{"group_view", "list"}});
        QMenu other;
        sessions()->fillMenu(&other, indexOf(list(), "example/site"));
        QVERIFY(actionOf(other, "Pin to Top"));
    }

    // In one list, a group with a session that needs input goes before the others.
    void needingInputMovesNoColumn()
    {
        add("plain", "aaa/plain", "Plain");
        begin();
        const auto headings = [this] {
            QStringList all;
            for (const QStringList &column : shown())
                all << column.first();
            return all;
        };
        const QStringList byName{"aaa/plain", "example/shop", "example/site"};
        QCOMPARE(headings(), byName); // the second one needs input
        live->board().apply({three->question(live->now(), "Which?")});
        QCOMPARE(panel->counts(), QStringLiteral("4 · 2 need input"));
        QCOMPARE(headings(), byName);

        // The groups inside a column are one under the other, as in the list.
        begin({{"group", QJsonArray{"agent", "project"}}});
        const QStringList inside = shown().first();
        QVERIFY(inside.indexOf("example/site") < inside.indexOf("aaa/plain"));

        begin({{"group_view", "list"}});
        QCOMPARE(list()->model()->index(0, 0).data().toString(), QStringLiteral("example/shop"));
    }

    // There is one selection, as in one list.
    void selecting()
    {
        begin();
        clickRow("First");
        QCOMPARE(sessions()->selectedSession(), one->key());
        clickRow("Third");
        QCOMPARE(sessions()->selectedSession(), three->key());
        QCOMPARE(selected(), QStringList{"Third"});
        QVERIFY(!column("First")->currentIndex().isValid());
        QVERIFY(column("Third")->hasFocus());

        clickRow("Second", Qt::ControlModifier);
        QCOMPARE(selected(), (QStringList{"Second", "Third"}));
        QCOMPARE(sessions()->selectedSession(), three->key()); // the one from before
        clickRow("Second", Qt::ControlModifier);
        QCOMPARE(selected(), QStringList{"Third"});

        // From the one that was clicked last to this one, with all rows between them.
        clickRow("First");
        clickRow("Third", Qt::ShiftModifier);
        QCOMPARE(selected(), (QStringList{"First", "Second", "example/site", "Third"}));
        clickRow("Second", Qt::ShiftModifier);
        QCOMPARE(selected(), (QStringList{"First", "Second"}));

        QTest::keySequence(column("Second"), QKeySequence::SelectAll);
        QCOMPARE(selected().size(), 5);
        // The empty part of any column ends it.
        SessionColumnView *site = column("Third");
        QTest::mouseClick(site->viewport(), Qt::LeftButton, {},
                          site->viewport()->rect().bottomLeft() + QPoint(9, -9));
        QCOMPARE(selected(), QStringList());
        QCOMPARE(sessions()->selectedSession(), QString());
    }

    void menuOfSeveral()
    {
        begin();
        clickRow("First");
        clickRow("Third", Qt::ControlModifier);
        QMenu menu;
        sessions()->fillMenu(&menu, indexOf(list(), "Third"));
        menu.findChild<QAction *>("archive")->trigger();
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop", "Second"}}));
    }

    void theKeys()
    {
        begin({{"group", QJsonArray{"project", "state"}}});
        clickRow("Second");
        QSignalSpy chosen(sessions(), &SessionListPanel::selectedByUser);
        // To the row at the same height, or the last one of a shorter column.
        QTest::keyClick(column("Second"), Qt::Key_Right);
        QCOMPARE(selected(), QStringList{"Third"});
        QVERIFY(column("Third")->hasFocus());
        QCOMPARE(chosen.size(), 1);
        QTest::keyClick(column("Third"), Qt::Key_Right); // the last column
        QCOMPARE(selected(), QStringList{"Third"});
        QTest::keyClick(column("Third"), Qt::Key_Left);
        QVERIFY(column("Second")->hasFocus());
        QCOMPARE(column(selected().value(0)), column("Second"));

        // A heading in a column closes first, and opens.
        QTest::keyClick(column("First"), Qt::Key_Home);
        QCOMPARE(selected(), QStringList{"example/shop"});
        QTest::keyClick(column("First"), Qt::Key_Down);
        QCOMPARE(selected(), QStringList{"Needs input"});
        QTest::keyClick(column("Second"), Qt::Key_Left);
        QCOMPARE(shown().first(),
                 (QStringList{"example/shop", "Needs input", "Working", "Second"}));
        QTest::keyClick(column("Second"), Qt::Key_Right);
        QCOMPARE(shown().first().size(), 5);
        QTest::keyClick(column("Second"), Qt::Key_Right); // is open already
        QVERIFY(column("Third")->hasFocus());

        // From heading to heading. Return closes a column and opens it.
        QTest::keyClick(column("Third"), Qt::Key_Home);
        QTest::keyClick(column("Third"), Qt::Key_Left);
        QCOMPARE(selected(), QStringList{"example/shop"});
        QTest::keyClick(column("example/shop"), Qt::Key_Return);
        QCOMPARE(shown().first(), QStringList{"example/shop"});
        QTest::keyClick(column("example/shop"), Qt::Key_Right);
        QTest::keyClick(column("Third"), Qt::Key_Left);
        QCOMPARE(selected(), QStringList{"example/shop"});
        QTest::keyClick(column("example/shop"), Qt::Key_Return);
        QCOMPARE(shown().first().size(), 5);

        // Shift takes what is between them too.
        begin();
        clickRow("Second");
        QTest::keyClick(column("Second"), Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(selected(), (QStringList{"Second", "example/site", "Third"}));
        QTest::keyClick(column("Third"), Qt::Key_Left, Qt::ShiftModifier);
        QCOMPARE(selected().last(), "Second");
        // Return opens a session.
        clickRow("Third");
        QTest::keyClick(column("Third"), Qt::Key_Return);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), three->key());
        details->close();
    }

    // A closed column is a strip, and stays in its place.
    void closing()
    {
        begin();
        const int width = column("First")->width();
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        clickRow("example/shop");
        QCOMPARE(saved.size(), 1);
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop"}, {"example/site", "Third"}}));
        SessionColumnView *strip = column("example/shop");
        QVERIFY(strip->isStrip());
        QVERIFY(strip->width() < 60 && strip->height() > 200);
        QVERIFY(column("Third")->width() > width);
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        QCOMPARE(panel->settings().value("collapsed").toArray().size(), 1);
        // Anywhere on it opens it.
        QTest::mouseClick(strip->viewport(), Qt::LeftButton, {},
                          strip->viewport()->rect().center());
        QCOMPARE(shown().first().size(), 3);

        QMenu menu;
        sessions()->fillMenu(&menu, {});
        actionOf(menu, "Collapse All Groups")->trigger();
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop"}, {"example/site"}}));
        // A notification opens the one that it needs.
        sessions()->showSession(three->key());
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop"}, {"example/site", "Third"}}));
        QCOMPARE(selected(), QStringList{"Third"});
    }

    void scrollsSideways()
    {
        addProjects(6);
        begin();
        QCOMPARE(shown().size(), 8);
        for (const SessionColumnView *view : columns()->columns())
            QCOMPARE(view->width(), SessionColumns::kLeastWidth);
        QVERIFY(!isInSight("Session 5"));
        sessions()->showSession("claude:p5");
        QVERIFY(isInSight("Session 5"));
        QVERIFY(column("Session 5")->hasFocus());
        QCOMPARE(sessions()->selectedSession(), QStringLiteral("claude:p5"));
        // The keys take the columns with them.
        for (int i = 0; i < 7; ++i)
            QTest::keyClick(focused(), Qt::Key_Left);
        QCOMPARE(focused(), columns()->columns().front());
        QCOMPARE(columns()->horizontalScrollBar()->value(), 0);

        // What the user looks at stays there when a column comes before it.
        QScrollBar *bar = columns()->horizontalScrollBar();
        bar->setValue(SessionColumns::kLeastWidth * 2);
        const int before = placeOf("Session 3");
        Script early("early", "aaa/first");
        live->board().apply({early.question(live->now(), "Which?")});
        QCOMPARE(shown().size(), 9);
        QCOMPARE(placeOf("Session 3"), before);

        // One alone has no more than the panel, however narrow.
        panel->setSettings(
            {{"group_view", "columns"}, {"filter", only("project", "example/site")}});
        panel->resize(220, 400);
        QCOMPARE(column("Third")->width(), columns()->width());
        QCOMPARE(bar->maximum(), 0);
    }

    // The heading stays, and what is under it is not clicked through it.
    void scrollsDown()
    {
        addSessions(30);
        begin({{"order", "title"}, {"needs_input_first", false}});
        SessionColumnView *shop = column("First");
        const int heading = shop->headingHeight();
        sessions()->showSession("claude:s29");
        QScrollBar *bar = shop->verticalScrollBar();
        QVERIFY(bar->value() > 0);
        QCOMPARE(column("Third")->verticalScrollBar()->value(), 0);
        QCOMPARE(shop->visualRect(shop->model()->index(0, 0)).top(), 0);
        QCOMPARE(shop->indexAt(QPoint(5, heading / 2)).row(), 0);
        QVERIFY(shop->indexAt(QPoint(5, heading + 1)).row() > 0);
        // Upwards no row hides under it.
        const auto rowOfCurrent = [&] { return shop->visualRect(shop->currentIndex()); };
        while (shop->currentIndex().row() > 5) {
            QTest::keyClick(shop, Qt::Key_Up);
            QVERIFY(rowOfCurrent().top() >= heading);
        }

        // What the user looks at stays when a session comes above it.
        bar->setValue(bar->maximum() / 2);
        const QModelIndex top = shop->indexAt(QPoint(5, heading + 1));
        const QString title = top.data().toString();
        const int place = shop->visualRect(top).top();
        Script early("early");
        Event event = early.start(live->now());
        event.title = "An early one";
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
        QCOMPARE(shown().first().value(1), QStringLiteral("An early one"));
        QCOMPARE(shop->visualRect(indexOf(shop, title)).top(), place);

        // It is drawn over the rows, and not moved with them.
        bar->setValue(0);
        shop->clearSelection();
        const auto drawn = [&] {
            return shop->viewport()
                ->grab(QRect(0, 0, shop->viewport()->width(), heading))
                .toImage();
        };
        const QImage before = drawn();
        bar->setValue(heading + 7);
        QCOMPARE(drawn(), before);
    }

    void dragging()
    {
        const Category work = live->board().addCategory("Work", {});
        live->board().setSessionCategory(three->key(), work.id);
        begin({{"group", QJsonArray{"category"}}});
        QCOMPARE(shown(), (QList<QStringList>{{"Work", "Third"}, //
                                              {"Uncategorized", "First", "Second"}}));
        // All that is selected goes, also from another column than the one that is dragged from.
        clickRow("First");
        SessionColumnView *from = column("First");
        std::unique_ptr<QMimeData> mime(from->model()->mimeData({indexOf(from, "First")}));
        QVERIFY(!drop(*mime, from, middleOf(from, "Second"))); // where it is already
        QVERIFY(drop(*mime, column("Third"), middleOf(column("Third"), "Work")));
        QCOMPARE(session(*one).category.id, work.id);
        QCOMPARE(session(*two).category.id, qint64(0));
        // The selection goes with it, and so do the keys.
        QCOMPARE(selected(), QStringList{"First"});
        QCOMPARE(focused(), column("Third"));

        clickRow("Second");
        clickRow("Third", Qt::ControlModifier);
        from = column("Third");
        mime.reset(from->model()->mimeData({indexOf(from, "Third")}));
        // Its empty part is a place to drop too. The column that is left empty goes.
        SessionColumnView *to = column("Second");
        QVERIFY(drop(*mime, to, to->viewport()->rect().bottomLeft() + QPoint(9, -9)));
        QCOMPARE(session(*three).category.id, qint64(0));
        QCOMPARE(shown(), (QList<QStringList>{{"Work", "First"}, //
                                              {"Uncategorized", "Second", "Third"}}));
        // Onto a closed one.
        clickRow("Work");
        mime.reset(to->model()->mimeData({indexOf(to, "Second")}));
        QVERIFY(drop(*mime, column("Work"), column("Work")->viewport()->rect().center()));
        QCOMPARE(session(*two).category.id, work.id);

        // With other groups there is nowhere to drop.
        begin();
        mime.reset(column("First")->model()->mimeData({indexOf(column("First"), "First")}));
        QVERIFY(!drop(*mime, column("Third"), middleOf(column("Third"), "Third")));
    }

    // A drag near an end scrolls the columns.
    void draggingToAnEnd()
    {
        addProjects(6);
        begin();
        QScrollBar *bar = columns()->horizontalScrollBar();
        SessionColumnView *view = column("Third");
        const std::unique_ptr<QMimeData> mime(view->model()->mimeData({indexOf(view, "Third")}));
        const auto moveTo = [&](int x) {
            for (SessionColumnView *under : columns()->columns()) {
                const QPoint at = under->viewport()->mapFrom(columns(), QPoint(x, 90));
                if (!under->viewport()->rect().contains(at))
                    continue;
                QDragEnterEvent enter(at, Qt::MoveAction, mime.get(), Qt::LeftButton, {});
                QApplication::sendEvent(under->viewport(), &enter);
                QDragMoveEvent move(at, Qt::MoveAction, mime.get(), Qt::LeftButton, {});
                QApplication::sendEvent(under->viewport(), &move);
                return;
            }
        };
        moveTo(350);
        m_time.advance(200ms);
        QCOMPARE(bar->value(), 0);
        moveTo(columns()->width() - 5);
        m_time.advance(200ms);
        const int reached = bar->value();
        QVERIFY(reached > 0);
        moveTo(350);
        m_time.advance(200ms);
        QCOMPARE(bar->value(), reached);
        moveTo(5);
        m_time.advance(5s);
        QCOMPARE(bar->value(), 0);
    }

    void isSaved()
    {
        begin({{"later", 1}});
        clickRow("example/shop");
        const QJsonObject settings = panel->settings();
        QCOMPARE(settings.value("group_view"), QJsonValue("columns"));
        QCOMPARE(settings.value("later"), QJsonValue(1));
        panel = live->make("sessions", settings); // as after a restart
        show();
        QCOMPARE(shown(), (QList<QStringList>{{"example/shop"}, {"example/site", "Third"}}));
        // Off, nothing is written.
        begin({{"group_view", "list"}});
        QVERIFY(!panel->settings().contains("group_view"));
    }

    void onAndOffWithASelection()
    {
        begin({{"group_view", "list"}});
        list()->setCurrentIndex(indexOf(list(), "Third"));
        list()->setFocus();
        QVERIFY(list()->hasFocus());
        QSignalSpy changed(sessions(), &SessionListPanel::selectedSessionChanged);
        begin();
        QCOMPARE(selected(), QStringList{"Third"});
        QCOMPARE(focused(), column("Third"));
        clickRow("Second");
        begin({{"group_view", "list"}});
        QVERIFY(list()->isVisible() && !columns()->isVisible());
        QVERIFY(columns()->columns().empty());
        QVERIFY(list()->hasFocus());
        QCOMPARE(list()->currentIndex().data().toString(), QStringLiteral("Second"));
        QCOMPARE(selected(), QStringList{"Second"});
        QCOMPARE(changed.size(), 1); // by the click alone
        panel->setFocus();
        QVERIFY(list()->hasFocus());
        begin();
        panel->setFocus();
        QCOMPARE(focused(), column("Second"));
    }

    void groupsThatComeAndGo()
    {
        live->board().apply({three->turn(live->now() - 1min)});
        begin({{"group", QJsonArray{"state"}}});
        QCOMPARE(shown(),
                 (QList<QStringList>{{"Needs input", "First"}, {"Working", "Third", "Second"}}));
        clickRow("Second");
        SessionColumnView *working = column("Second");
        QSignalSpy chosen(sessions(), &SessionListPanel::selectedByUser);
        live->board().apply({two->ask(live->now(), "May I?")});
        QCOMPARE(shown(),
                 (QList<QStringList>{{"Needs input", "Second", "First"}, {"Working", "Third"}}));
        QCOMPARE(selected(), QStringList{"Second"});
        QCOMPARE(focused(), column("Second"));
        QCOMPARE(column("Third"), working); // a group keeps its view

        // The last one of a group takes the column with it, and the next group brings one.
        live->board().apply({three->end(live->now())});
        QCOMPARE(shown().size(), 2);
        QCOMPARE(shown().last(), (QStringList{"Ended", "Third"}));
        live->board().apply({one->end(live->now()), two->end(live->now())});
        QCOMPARE(shown().size(), 1);
        QCOMPARE(selected(), QStringList{"Second"});
        QCOMPARE(focused(), columns()->columns().front());
        QVERIFY(chosen.isEmpty()); // the user did nothing
        panel->setSettings({{"group_view", "columns"}, {"filter", only("project", "nothing")}});
        QVERIFY(shown().isEmpty() && columns()->isVisible());
        QCOMPARE(sessions()->selectedSession(), QString());
        begin();
        QCOMPARE(shown().size(), 2);
    }

    // Many at once, for which the models start again.
    void manyChanges()
    {
        begin();
        clickRow("Third");
        addSessions(60);
        addProjects(4);
        QCOMPARE(shown().size(), 6);
        QCOMPARE(selected(), QStringList{"Third"});
        QCOMPARE(focused(), column("Third"));
        QCOMPARE(shown().first().size(), 63);
    }

    void theDetailsBeside()
    {
        addProjects(3);
        panel.reset();
        begin({{"details_beside", true}});
        panel->resize(1300, 500);
        auto *side = panel->findChild<SessionSide *>("sessionSide");
        QVERIFY(isInSight("Session 1"));
        const QPoint at = middleOf(column("Session 1"), "Session 1");
        QWidget *under = column("Session 1")->viewport();
        QTest::mouseClick(under, Qt::LeftButton, {}, at);
        QVERIFY(side->isVisible());
        QCOMPARE(side->session(), QStringLiteral("claude:p1"));
        QVERIFY(isInSight("Session 1")); // with less room for the columns
        QTest::keyClick(focused(), Qt::Key_Left);
        QCOMPARE(side->session(), QStringLiteral("claude:p0"));
        QTest::keyClick(focused(), Qt::Key_Escape);
        QVERIFY(!side->isVisible());
        QCOMPARE(focused(), column("Session 0"));

        // The second click of a double click means the row of the first.
        clickRow("Session 1");
        QVERIFY(side->isVisible());
        QTest::mouseDClick(focused()->viewport(), Qt::LeftButton, {}, QPoint(5, 200));
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), QStringLiteral("claude:p1"));
        details->close();
    }

    // Another layout, and the colors of the groups.
    void howTheyLook()
    {
        begin({{"group_colouring", "one"}, {"group_colour", "#ff0000"}});
        const auto drawing = [this](const QString &title) {
            const SessionColumnView *view = column(title);
            const auto *delegate = qobject_cast<RowDelegate *>(view->itemDelegate());
            return delegate->arrange(indexOf(view, title), view->width(), view->width(),
                                     delegate->styleOf(*view));
        };
        QCOMPARE(drawing("example/shop").edge, QColor("#ff0000"));
        panel->setSettings({{"group_view", "columns"}});
        QVERIFY(!drawing("example/shop").edge.isValid());
        // Each column places its rows again.
        const auto heightOf = [this](const QString &title) {
            return column(title)->visualRect(indexOf(column(title), title)).height();
        };
        useRows(live->data(), {.spacing = RowsLook::Spacing::Tight});
        const int tight = heightOf("Third");
        useRows(live->data(), {.spacing = RowsLook::Spacing::Wide});
        QVERIFY(heightOf("Third") > tight);
        QCOMPARE(heightOf("Third"), drawing("Third").height);
    }

private:
    void begin(QJsonObject settings = {})
    {
        if (!settings.contains("group_view"))
            settings.insert("group_view", "columns");
        if (panel) {
            panel->setSettings(settings);
            return;
        }
        if (live->data().isLive()) {
            panel = live->make("sessions", settings);
            show();
        } else {
            start(settings);
        }
        panel->activateWindow();
        QVERIFY(waitForWindowActive(panel.get()));
    }
    static QJsonObject only(const QString &field, const QString &value)
    {
        return {{field, QJsonObject{{"include", QJsonArray{value}}}}};
    }
    void add(const QString &id, const QString &project, const QString &title)
    {
        Script script(id, project);
        Event event = script.start(live->now() - 2h);
        event.title = title;
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
    }
    void addProjects(int count)
    {
        for (int i = 0; i < count; ++i)
            add(QStringLiteral("p%1").arg(i), QStringLiteral("more/p%1").arg(i),
                QStringLiteral("Session %1").arg(i));
    }
    void addSessions(int count)
    {
        QList<Event> events;
        for (int i = 0; i < count; ++i) {
            const QString id = QStringLiteral("s%1").arg(i, 2, 10, QLatin1Char('0'));
            Script script(id);
            Event event = script.start(live->now() - 2h);
            event.title = "One of many " + id;
            event.titleSource = TitleSource::Custom;
            events << event;
        }
        live->board().apply(events);
    }

    SessionColumns *columns() const { return panel->findChild<SessionColumns *>(); }
    // The titles in each column, from the left.
    QList<QStringList> shown() const
    {
        QList<QStringList> all;
        for (const SessionColumnView *view : columns()->columns()) {
            QStringList texts;
            for (int row = 0; row < view->model()->rowCount(); ++row)
                texts << view->model()->index(row, 0).data().toString();
            all << texts;
        }
        return all;
    }
    SessionColumnView *column(const QString &title) const
    {
        const auto all = columns()->columns();
        const auto found = std::ranges::find_if(
            all, [&](const SessionColumnView *view) { return rowOf(view, title) >= 0; });
        return found == all.end() ? nullptr : *found;
    }
    SessionColumnView *focused() const
    {
        const auto all = columns()->columns();
        const auto found = std::ranges::find_if(all, &QWidget::hasFocus);
        return found == all.end() ? nullptr : *found;
    }
    // What the columns show as selected, which is what the whole list has.
    QStringList selected() const
    {
        const auto textsOf = [](const QAbstractItemView *view) {
            QModelIndexList rows = view->selectionModel()->selectedIndexes();
            std::ranges::sort(rows, {}, &QModelIndex::row);
            QStringList texts;
            for (const QModelIndex &index : std::as_const(rows))
                texts << index.data().toString();
            return texts;
        };
        const QStringList whole = textsOf(list());
        QStringList all;
        for (const SessionColumnView *view : columns()->columns())
            all << textsOf(view);
        if (columns()->isOn() && all != whole)
            return {"the columns have", all.join(u','), "and the list", whole.join(u',')};
        return whole;
    }
    void clickRow(const QString &title, Qt::KeyboardModifiers modifiers = {}) const
    {
        SessionColumnView *view = column(title);
        QTest::mouseClick(view->viewport(), Qt::LeftButton, modifiers, middleOf(view, title));
    }
    int placeOf(const QString &title) const
    {
        return column(title)->mapTo(columns(), QPoint()).x();
    }
    bool isInSight(const QString &title) const
    {
        const int left = placeOf(title);
        return left >= 0 && left + column(title)->width() <= columns()->width();
    }
    static bool drop(const QMimeData &mime, const QAbstractItemView *view, const QPoint &at)
    {
        QWidget *viewport = view->viewport();
        QDragEnterEvent enter(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &enter);
        QDragMoveEvent move(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &move);
        if (!move.isAccepted()) {
            QDragLeaveEvent leave;
            QApplication::sendEvent(viewport, &leave);
            return false;
        }
        QDropEvent dropped(at, Qt::MoveAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(viewport, &dropped);
        return dropped.isAccepted();
    }

    VirtualTime &m_time = VirtualTime::get();
};

QTEST_MAIN(ListColumnsTest)
#include "tst_listcolumns.moc"
