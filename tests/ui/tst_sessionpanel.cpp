// The session list as a widget, over a board in memory: its groups, menus, clicks and dragging,
// and how it keeps its place.
#include "InMemorySessionPanelFixture.h"
#include "UrlSink.h"
#include "platform/gui/Desktop.h"
#include "ui/HiddenBanner.h"
#include "ui/data/SessionSearch.h"
#include "ui/data/Texts.h"
#include "ui/rows/RowDelegate.h"
#include "ui/sessions/SessionCommands.h"
#include "ui/sessions/SessionDetails.h"

#include <QDialog>
#include <QDropEvent>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalSpy>

using namespace highraven;
using namespace highraven::testing;

class SessionPanelTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    void showsGroupsAndCounts()
    {
        start();
        QCOMPARE(titles(), (QStringList{"shop", "First", "Second", "site", "Third"}));
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        QSignalSpy counts(panel.get(), &mirante::PanelWidget::countsChanged);
        live->board().apply({two->ask(live->now(), "May I?")});
        QCOMPARE(panel->counts(), QStringLiteral("3 · 2 need input"));
        QVERIFY(!counts.isEmpty());
    }

    // A click on a header closes the group and the settings keep that. A session does not react.
    void collapsing()
    {
        start();
        QSignalSpy saved(panel.get(), &mirante::PanelWidget::settingsChanged);
        click("shop");
        QCOMPARE(titles(), (QStringList{"shop", "site", "Third"}));
        QCOMPARE(saved.size(), 1);
        const QJsonObject settings = panel->settings();
        click("Third");
        QCOMPARE(saved.size(), 1);

        panel = live->make("sessions", settings); // as after a restart
        show();
        QCOMPARE(titles(), (QStringList{"shop", "site", "Third"}));

        // By the keys, too.
        list()->setCurrentIndex(indexOf(list(), "shop"));
        QTest::keyClick(list(), Qt::Key_Left); // is closed already
        QCOMPARE(list()->model()->rowCount(), 3);
        QTest::keyClick(list(), Qt::Key_Right);
        QCOMPARE(list()->model()->rowCount(), 5);
        QCOMPARE(list()->currentIndex().data().toString(), QStringLiteral("shop"));
        QTest::keyClick(list(), Qt::Key_Return);
        QCOMPARE(list()->model()->rowCount(), 3);

        QMenu menu;
        sessions()->fillMenu(&menu, {});
        actionOf(menu, "Collapse All Groups")->trigger();
        QCOMPARE(titles(), (QStringList{"shop", "site"}));
        actionOf(menu, "Expand All Groups")->trigger();
        QCOMPARE(list()->model()->rowCount(), 5);
    }

    void opensTheDetails()
    {
        start();
        const QPoint at = middleOf(list(), "Third");
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        QVERIFY(!windowNamed("sessionDetails"));
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, at);
        auto *details = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(details);
        QCOMPARE(details->session(), three->key());
        // One for each session.
        QTest::keyClick(list(), Qt::Key_Return);
        int count = 0;
        for (const QWidget *widget : QApplication::topLevelWidgets())
            count += widget->objectName() == "sessionDetails" && widget->isVisible() ? 1 : 0;
        QCOMPARE(count, 1);
        details->close();
    }

    void opensLinks()
    {
        start();
        QUrl opened;
        list()->setOpenLink([&](const QUrl &url) { opened = url; });
        const QModelIndex index = indexOf(list(), "Second");
        const QRect row = list()->visualRect(index);
        const auto *delegate = qobject_cast<RowDelegate *>(list()->itemDelegate());
        QPoint link;
        const RowDrawing drawing =
            delegate->arrange(index, row.width(), list()->width(), delegate->styleOf(*list()));
        for (const RowPart &part : drawing.parts) {
            if (!part.link.isEmpty())
                link = row.topLeft() + part.rect.center();
        }
        QVERIFY(!link.isNull());
        QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, link);
        QCOMPARE(opened, QUrl("https://github.com/example/shop/pull/7"));
        // Two quick clicks on it are not a double click on the row.
        QTest::mouseDClick(list()->viewport(), Qt::LeftButton, Qt::NoModifier, link);
        QVERIFY(!windowNamed("sessionDetails"));
    }

    void opensItInItsApp()
    {
        Event open = one->turn(live->now());
        open.open =
            OpenLinks{"https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB",
                      "claude://claude.ai/epitaxy/local_1a"};
        live->board().apply({open});
        live->choice.self = "laptop"; // where the session is
        start();
        QVERIFY(!menuOf("Second")->findChild<QAction *>("openInApp")); // has no links

        UrlSink sink;
        const auto menu = menuOf("First");
        auto *item = menu->findChild<QAction *>("openInApp");
        QVERIFY(item);
        QCOMPARE(item->text(), QStringLiteral("Open in Claude"));
        item->trigger();
        // The app is on this computer, or it is not.
        const bool hasApp = desktop::hasProgramFor("claude");
        QCOMPARE(sink.opened, QUrl(hasApp ? open.open->local : open.open->web));
        auto *page = menu->findChild<QAction *>("openPage");
        QCOMPARE(page != nullptr, hasApp);
        if (page) {
            page->trigger();
            QCOMPARE(sink.opened, QUrl(open.open->web));
        }

        // With a second account, it says which one the app must show.
        Event here = one->tool(live->now());
        here.accountId = "work";
        Script other("other");
        Event there = other.start(live->now());
        there.accountId = "home";
        live->board().apply({here, there});
        for (const char *account : {"work", "home"})
            live->board().setAccountName(account, account);
        QCOMPARE(menuOf("First")->findChild<QAction *>("openInApp")->text(),
                 QStringLiteral("Open in Claude (work)"));
    }

    void opensItsPageHere()
    {
        Event open = one->turn(live->now());
        open.open = OpenLinks{"https://claude.ai/code/session_01AB", {}, {}};
        live->board().apply({open});
        start();
        // Only in a program that can.
        QVERIFY(!menuOf("First")->findChild<QAction *>("openHere"));
        live->data().setShowsPages(true);
        QVERIFY(!menuOf("Second")->findChild<QAction *>("openHere")); // has no page
        QSignalSpy wanted(&live->data(), &CollectorData::pageWanted);
        const auto menu = menuOf("First");
        auto *item = menu->findChild<QAction *>("openHere");
        QVERIFY(item);
        QCOMPARE(item->text(), QStringLiteral("Open in the Built-in Browser"));
        UrlSink sink;
        item->trigger();
        QCOMPARE(wanted.size(), 1);
        QCOMPARE(wanted.first().first().value<Session>().open.web, open.open->web);
        QVERIFY(sink.opened.isEmpty());
    }

    void middleClickOpensItInItsApp()
    {
        Event open = one->turn(live->now());
        open.open = OpenLinks{
            "https://claude.ai/code/session_01AB", "claude://claude.ai/code/session_01AB", {}};
        Event onlyPage = three->turn(live->now());
        onlyPage.open = OpenLinks{"https://claude.ai/code/session_02CD", {}, {}};
        live->board().apply({open, onlyPage});
        start();
        UrlSink sink;
        const auto middle = [this](const QString &text,
                                   Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QTest::mouseClick(list()->viewport(), Qt::MiddleButton, modifiers,
                              middleOf(list(), text));
        };
        click("Third"); // selected, and stays so
        middle("First");
        // Never the page in place of the app, which this computer has or has not.
        QCOMPARE(sink.opened, desktop::hasProgramFor("claude") ? QUrl(open.open->app) : QUrl());
        sink.opened.clear();
        middle("Third");
        QVERIFY(sink.opened.isEmpty());
        // With Shift always the page.
        middle("Third", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(onlyPage.open->web));
        middle("First", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(open.open->web));
        // Option-click (Alt+click elsewhere) does the same, for a touchpad without a middle button.
        const auto optionClick = [this](const QString &text,
                                        Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
            QTest::mouseClick(list()->viewport(), Qt::LeftButton, Qt::AltModifier | modifiers,
                              middleOf(list(), text));
        };
        sink.opened.clear();
        optionClick("First");
        QCOMPARE(sink.opened, desktop::hasProgramFor("claude") ? QUrl(open.open->app) : QUrl());
        sink.opened.clear();
        optionClick("Third");
        QVERIFY(sink.opened.isEmpty());
        optionClick("Third", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(onlyPage.open->web));
        QCOMPARE(list()->selectionModel()->selectedIndexes(),
                 QModelIndexList{indexOf(list(), "Third")});
        QVERIFY(!windowNamed("sessionDetails"));

        // Nothing for a session without links, for a group, or when let go on another row.
        sink.opened.clear();
        middle("Second");
        middle("Second", Qt::ShiftModifier);
        const int rows = list()->model()->rowCount();
        middle("shop");
        QCOMPARE(list()->model()->rowCount(), rows);
        QTest::mousePress(list()->viewport(), Qt::MiddleButton, Qt::ShiftModifier,
                          middleOf(list(), "First"));
        QTest::mouseRelease(list()->viewport(), Qt::MiddleButton, Qt::ShiftModifier,
                            middleOf(list(), "Third"));
        QVERIFY(sink.opened.isEmpty());
    }

    void showsItsTerminal()
    {
        Event inTerminal = one->turn(live->now());
        inTerminal.open = OpenLinks{.web = {}, .app = {}, .local = {}, .terminal = true};
        Event onlyPage = three->turn(live->now());
        onlyPage.open = OpenLinks{
            .web = "https://claude.ai/code/session_02CD", .app = {}, .local = {}, .terminal = true};
        live->board().apply({inTerminal, onlyPage});
        live->choice.self = "laptop"; // where the sessions are
        start();
        UrlSink sink;
        QSignalSpy wanted(&live->data(), &CollectorData::terminalWanted);
        QVERIFY(!menuOf("Second")->findChild<QAction *>("showTerminal"));
        const auto menu = menuOf("First");
        QVERIFY(!menu->findChild<QAction *>("openInApp")); // it has no link
        auto *item = menu->findChild<QAction *>("showTerminal");
        QVERIFY(item);
        item->trigger();
        QCOMPARE(wanted.size(), 1);
        const QString first = wanted.takeFirst().first().toString();
        QCOMPARE(first, indexOf(list(), "First").isValid() ? inTerminal.sessionKey() : QString());

        // A middle click too, where there is no app to open. With Shift still the page.
        const auto middle = [this](const QString &text, Qt::KeyboardModifiers modifiers) {
            QTest::mouseClick(list()->viewport(), Qt::MiddleButton, modifiers,
                              middleOf(list(), text));
        };
        middle("First", Qt::NoModifier);
        middle("Third", Qt::NoModifier);
        QCOMPARE(wanted.size(), 2);
        QVERIFY(sink.opened.isEmpty());
        middle("First", Qt::ShiftModifier);
        QVERIFY(sink.opened.isEmpty());
        middle("Third", Qt::ShiftModifier);
        QCOMPARE(sink.opened, QUrl(onlyPage.open->web));
        QCOMPARE(wanted.size(), 2);
    }

    void categoriesFromTheMenu()
    {
        const Category work = live->board().addCategory("Client & work", "#3b82f6");
        start();
        QCOMPARE(live->data().categories().categories.size(), 1);
        {
            const auto menu = menuOf("First");
            QAction *choice = actionOf(*menu, "Client && work");
            QVERIFY(choice && !choice->isChecked());
            QVERIFY(actionOf(*menu, "The Project's Default")->isChecked());
            choice->trigger();
        }
        QCOMPARE(session(*one).category.id, work.id);
        QCOMPARE(session(*one).category.source, SessionCategory::Source::Manual);
        QVERIFY(actionOf(*menuOf("First"), "Client && work")->isChecked());
        actionOf(*menuOf("First"), "The Project's Default")->trigger();
        QCOMPARE(session(*one).category.id, qint64(0));

        // Of the project, from its header: for all its sessions.
        {
            const auto menu = menuOf("shop");
            auto *choices = menu->findChild<QMenu *>("projectCategoryMenu");
            QVERIFY(choices);
            actionOf(*choices, "Client && work")->trigger();
        }
        QCOMPARE(session(*two).category.id, work.id);
        QCOMPARE(session(*one).category.source, SessionCategory::Source::Project);
        QCOMPARE(session(*three).category.id, qint64(0));
    }

    void renaming()
    {
        start();
        {
            const auto menu = menuOf("First");
            QVERIFY(!menu->findChild<QAction *>("restoreTitle"));
            onDialogShown("titleDialog", [](QWidget *dialog) {
                auto *title = dialog->findChild<QLineEdit *>("title");
                QCOMPARE(title->text(), QStringLiteral("First"));
                QVERIFY(!dialog->findChild<QPushButton *>("restoreTitle"));
                title->setText("The cart");
                qobject_cast<QDialog *>(dialog)->accept();
            });
            menu->findChild<QAction *>("renameSession")->trigger();
        }
        QCOMPARE(titles(), (QStringList{"shop", "The cart", "Second", "site", "Third"}));
        QCOMPARE(session(*one).originalTitle, QStringLiteral("First"));
        QVERIFY(indexOf(list(), "The cart")
                    .data(Qt::AccessibleTextRole)
                    .toString()
                    .contains(texts::renamed(session(*one))));
        // The search finds it by both.
        QVERIFY(SessionSearch("cart").matches(session(*one)));
        QVERIFY(SessionSearch("first").matches(session(*one)));

        // Unchanged, it stays as it is.
        onDialogShown("titleDialog",
                      [](QWidget *dialog) { qobject_cast<QDialog *>(dialog)->accept(); });
        menuOf("Second")->findChild<QAction *>("renameSession")->trigger();
        QVERIFY(!session(*two).isRenamed);

        {
            const auto menu = menuOf("The cart");
            auto *restore = menu->findChild<QAction *>("restoreTitle");
            QVERIFY(menu->toolTipsVisible());
            QCOMPARE(restore->toolTip(), QStringLiteral("First"));
            restore->trigger();
        }
        QCOMPARE(titles(), (QStringList{"shop", "First", "Second", "site", "Third"}));
        QVERIFY(!session(*one).isRenamed);

        // From the dialog, and several at once.
        live->data().setTitle(one->key(), "One");
        onDialogShown("titleDialog", [](QWidget *dialog) {
            QCOMPARE(dialog->findChild<QLabel *>("originalTitle")->text(), QStringLiteral("First"));
            dialog->findChild<QPushButton *>("restoreTitle")->click();
        });
        menuOf("One")->findChild<QAction *>("renameSession")->trigger();
        QVERIFY(!session(*one).isRenamed);
        live->data().setTitle(one->key(), "One");
        live->data().setTitle(two->key(), "Two");
        list()->selectionModel()->select(indexOf(list(), "One"), QItemSelectionModel::Select);
        list()->selectionModel()->select(indexOf(list(), "Two"), QItemSelectionModel::Select);
        QMenu menu;
        sessions()->fillMenu(&menu, indexOf(list(), "One"));
        QVERIFY(!menu.findChild<QAction *>("renameSession"));
        menu.findChild<QAction *>("restoreTitle")->trigger();
        QVERIFY(!session(*one).isRenamed && !session(*two).isRenamed);
    }

    // Only where something takes it: here the groups of the categories.
    void dragsOnlyWhereSomethingTakesIt()
    {
        start();
        QVERIFY(!list()->dragEnabled());
        panel->setSettings({{"group", QJsonArray{"category"}}});
        QVERIFY(list()->dragEnabled());
        panel->setSettings({});
        QVERIFY(!list()->dragEnabled());
    }

    void settingAside()
    {
        const QJsonObject onlyAsking{{"status", QJsonObject{{"include", QJsonArray{"needs_you"}}}}};
        live->board().apply({three->question(live->now(), "And this?")});
        start({{"filter", onlyAsking}});
        QVERIFY(rowOf(list(), "First") >= 0 && rowOf(list(), "Third") >= 0);
        {
            const auto menu = menuOf("Third");
            QVERIFY(!menu->findChild<QAction *>("takeBack"));
            auto *aside = menu->findChild<QAction *>("setAside");
            QVERIFY(menu->toolTipsVisible());
            QCOMPARE(aside->toolTip(), SessionCommands::asideToolTip(false));
            aside->trigger();
        }
        QVERIFY(rowOf(list(), "Third") < 0); // of a panel with only what needs input
        QVERIFY(rowOf(list(), "First") >= 0);
        panel->setSettings({});
        QVERIFY(rowOf(list(), "Third") >= 0);
        QVERIFY(session(*three).isSetAside());
        // Nothing to set aside in one that works.
        QVERIFY(!menuOf("Second")->findChild<QAction *>("setAside"));
        const auto menu = menuOf("Third");
        QVERIFY(!menu->findChild<QAction *>("setAside"));
        auto *back = menu->findChild<QAction *>("takeBack");
        QVERIFY(menu->toolTipsVisible());
        QCOMPARE(back->toolTip(), SessionCommands::asideToolTip(true));
        back->trigger();
        QVERIFY(!session(*three).isSetAside());
    }

    void archiving()
    {
        start();
        HiddenBanner banner(live->data());
        list()->selectionModel()->select(indexOf(list(), "First"), QItemSelectionModel::Select);
        list()->selectionModel()->select(indexOf(list(), "Second"), QItemSelectionModel::Select);
        QMenu menu;
        sessions()->fillMenu(&menu, indexOf(list(), "First"));
        QVERIFY(!actionOf(menu, "Details...")); // of several
        menu.findChild<QAction *>("archive")->trigger();
        QCOMPARE(titles(), (QStringList{"site", "Third"}));

        // Undo brings all of them back.
        QVERIFY(!banner.isHidden());
        QCOMPARE(banner.text(), QStringLiteral("2 sessions hidden"));
        banner.findChild<QPushButton *>("undoHide")->click();
        QVERIFY(banner.isHidden());
        QVERIFY(!session(*one).archived && !session(*two).archived);
        QVERIFY(rowOf(list(), "First") >= 0 && rowOf(list(), "Second") >= 0);
        // One that is refused is not named, nor brought back.
        live->data().setArchived(QStringList{QStringLiteral("claude:nobody"), one->key()}, true);
        QVERIFY(!banner.isHidden());
        QCOMPARE(banner.text(), QStringLiteral("Hidden: First"));
        live->data().setArchived(QStringList{one->key(), two->key()}, true);
        QCOMPARE(titles(), (QStringList{"site", "Third"}));

        // Asked for, they show alone, or beside those in the states that are asked for.
        const QString status = toText(session(*three).status.kind);
        panel->setSettings({{"archived", true}, {"archived_only", true}});
        QVERIFY(rowOf(list(), "First") >= 0);
        QVERIFY(rowOf(list(), "Second") >= 0 && rowOf(list(), "Third") < 0);
        QVERIFY(panel->settings().value("archived_only").toBool());
        panel->setSettings(
            {{"archived", true},
             {"archived_only", true},
             {"filter", QJsonObject{{"status", QJsonObject{{"include", QJsonArray{status}}}}}}});
        QVERIFY(rowOf(list(), "First") >= 0 && rowOf(list(), "Third") >= 0);
        // What is around the panel narrows them all the same.
        panel->setOuterFilters({}, {{"status", QJsonObject{{"exclude", QJsonArray{status}}}}});
        QVERIFY(rowOf(list(), "Third") < 0);
        panel->setOuterFilters({}, {});

        // Or with the others, with the way back.
        panel->setSettings({{"archived", true}});
        QVERIFY(rowOf(list(), "First") >= 0);
        QVERIFY(rowOf(list(), "Third") >= 0);
        menuOf("First")->findChild<QAction *>("bringBack")->trigger();
        QVERIFY(!session(*one).archived);
    }

    // The list itself never moves or removes a row: the collector says where a session is.
    void dragging()
    {
        const Category work = live->board().addCategory("Work", {});
        live->board().setSessionCategory(three->key(), work.id);
        start({{"group", QJsonArray{"category"}}});
        QCOMPARE(titles(), (QStringList{"Work", "Third", "Uncategorized", "First", "Second"}));
        const std::unique_ptr<QMimeData> mime(
            list()->model()->mimeData({indexOf(list(), "First"), indexOf(list(), "Second")}));
        QVERIFY(mime);

        drop(*mime, "First"); // where they are already
        QCOMPARE(titles().size(), 5);
        live->client().setHoldRequests(true);
        QVERIFY(drop(*mime, "Work"));
        QCOMPARE(titles().size(), 5);
        live->client().setHoldRequests(false);
        QCOMPARE(session(*one).category.id, work.id);
        QCOMPARE(session(*two).category.id, work.id);
        QCOMPARE(titles().size(), 4);
        // Onto a session: the group that it is in. Uncategorized has gone with its last session.
        live->board().setSessionCategory(three->key(), 0);
        QCOMPARE(titles(), (QStringList{"Work", "First", "Second", "Uncategorized", "Third"}));
        const std::unique_ptr<QMimeData> other(
            list()->model()->mimeData({indexOf(list(), "First")}));
        QVERIFY(drop(*other, "Third"));
        QCOMPARE(session(*one).category.id, qint64(0));

        // With other groups there is nowhere to drop.
        panel->setSettings({{"group", QJsonArray{"project"}}});
        QVERIFY(!drop(*other, "site"));
    }

    // What the user looks at stays in its place when sessions come above it.
    void keepsItsPlace()
    {
        QList<Event> events;
        std::vector<Script> scripts;
        for (int i = 0; i < 40; ++i)
            scripts.emplace_back(QStringLiteral("s%1").arg(i, 2, 10, QLatin1Char('0')));
        for (Script &script : scripts) {
            Event event = script.start(live->now() - std::chrono::hours(2));
            event.title = script.key();
            event.titleSource = TitleSource::Custom;
            events << event;
        }
        live->board().apply(events);
        start({{"group", QJsonArray()}, {"order", "title"}});
        list()->scrollTo(indexOf(list(), "claude:s30"), QAbstractItemView::PositionAtTop);
        QVERIFY(list()->verticalScrollBar()->value() > 0);
        list()->setCurrentIndex(indexOf(list(), "claude:s31"));
        const int top = list()->visualRect(indexOf(list(), "claude:s30")).top();

        Script early("new");
        Event event = early.start(live->now());
        event.title = "An early one";
        event.titleSource = TitleSource::Custom;
        live->board().apply({event});
        QVERIFY(rowOf(list(), "An early one") >= 0);
        QCOMPARE(list()->visualRect(indexOf(list(), "claude:s30")).top(), top);
        QCOMPARE(list()->currentIndex().data().toString(), QStringLiteral("claude:s31"));
        QCOMPARE(list()->selectionModel()->selectedIndexes().size(), 1);
    }

    // For a tab that shows how many sessions there are, also of a list behind another tab.
    void countsWhileHidden()
    {
        start();
        QCOMPARE(panel->itemCount().value_or(-1), 3);
        panel->hide();
        const auto add = [&](const QString &id) {
            Script script(id);
            live->board().apply({script.start(live->now())});
        };
        QSignalSpy counted(panel.get(), &mirante::PanelWidget::countsChanged);
        add("four");
        QCOMPARE(panel->itemCount().value_or(-1), 3); // nobody asks
        QCOMPARE(counted.size(), 0);

        panel->setItemCountWanted(true);
        QCOMPARE(panel->itemCount().value_or(-1), 4);
        QCOMPARE(counted.size(), 1);
        const int rows = list()->model()->rowCount();
        add("five");
        QCOMPARE(panel->itemCount().value_or(-1), 5);
        QCOMPARE(list()->model()->rowCount(), rows); // the rows wait until it is shown
        panel->setOuterFilters({{"project", QJsonObject{{"include", QJsonArray{"example/site"}}}}},
                               {});
        QCOMPARE(panel->itemCount().value_or(-1), 1);
        panel->setOuterFilters({}, {});

        panel->setItemCountWanted(false);
        add("six");
        QCOMPARE(panel->itemCount().value_or(-1), 5);
        panel->show();
        QCOMPARE(panel->itemCount().value_or(-1), 6);
        QCOMPARE(list()->model()->rowCount(), rows + 3);
    }

    void withoutTheCollector()
    {
        start();
        auto *note = panel->findChild<QLabel *>("panelNote");
        QVERIFY(!note->isVisible());
        live->choice.known[0].address = "127.0.0.1:1";
        live->data().client().reconnect();
        QVERIFY(note->isVisible());
        QVERIFY(note->text().startsWith("Home does not answer. This is from "));
        QCOMPARE(list()->model()->rowCount(), 5); // still there
        const auto menu = menuOf("First");
        QVERIFY(!menu->findChild<QAction *>("archive")->isEnabled());
        QVERIFY(!menu->findChild<QMenu *>("categoryMenu")->isEnabled());
        QVERIFY(!(list()->model()->flags(indexOf(list(), "First")) & Qt::ItemIsDropEnabled));

        live->choice.known[0].address = live->place();
        live->data().client().reconnect();
        QVERIFY(!note->isVisible());
    }

private:
    // The menu of a row, which a right click selects first.
    std::unique_ptr<QMenu> menuOf(const QString &text) const
    {
        const QModelIndex index = indexOf(list(), text);
        list()->setCurrentIndex(index);
        auto menu = std::make_unique<QMenu>();
        sessions()->fillMenu(menu.get(), index);
        return menu;
    }
    // Drops where a drag from this list would, and says whether the list took it.
    bool drop(const QMimeData &mime, const QString &onto) const
    {
        const QPoint at = middleOf(list(), onto);
        QWidget *viewport = list()->viewport();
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
};

QTEST_MAIN(SessionPanelTest)
#include "tst_sessionpanel.moc"
