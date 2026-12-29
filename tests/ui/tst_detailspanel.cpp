// The panel with the details of the session that is selected in the session lists of its dashboard.
#include "InMemoryPanels.h"
#include "samples/SampleSessions.h"
#include "ui/MainWindow.h"
#include "ui/dashboard/DashboardPage.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/panels/PanelDialog.h"
#include "ui/panels/SessionDetailsPanel.h"
#include "ui/panels/SessionListPanel.h"
#include "ui/rows/RowListView.h"
#include "ui/sessions/SessionDetails.h"
#include "ui/sessions/SessionSide.h"

#include <QCheckBox>
#include <QComboBox>
#include <QJsonArray>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>

using namespace highraven;
using namespace highraven::testing;
using namespace std::chrono_literals;

class DetailsPanelTest : public QObject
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
        const auto titled = [](Event event, const QString &title) {
            event.title = title;
            event.titleSource = TitleSource::Custom;
            return event;
        };
        live->board().apply({titled(shop->start(live->now() - 9min), "Shop"),
                             titled(site->start(live->now() - 5min), "Site")});
        window =
            std::make_unique<MainWindow>(AppPaths(folder->path()), live->registry, &live->data());
        window->resize(1500, 800);
        window->start();
        QVERIFY(live->connect());
        window->show();
        QVERIFY(waitForWindowExposed(window.get()));
        window->closeTab(window->current());
    }

    void cleanup()
    {
        window.reset();
        live.reset();
    }

    void followsTheSelection()
    {
        add({cell("a"), cell("d", {}, "details")});
        QCOMPARE(details()->session(), QString());
        QVERIFY(says("No session selected"));
        QVERIFY(!windowButton()->isEnabled());

        click("Shop");
        QCOMPARE(details()->session(), shop->key());
        QCOMPARE(details()->findChild<QLabel *>("sessionTitle")->text(), QStringLiteral("Shop"));
        click("Site");
        QCOMPARE(details()->session(), site->key());
        QTest::keyClick(view(), Qt::Key_Up);
        QTest::keyClick(view(), Qt::Key_Down);
        QCOMPARE(details()->session(), site->key());

        // Below the last row.
        const QPoint below(20, view()->viewport()->height() - 5);
        QVERIFY(!view()->indexAt(below).isValid());
        QTest::mouseClick(view()->viewport(), Qt::LeftButton, Qt::NoModifier, below);
        QCOMPARE(details()->session(), QString());
        QVERIFY(says("No session selected"));
        QVERIFY(!windowButton()->isEnabled());

        click("Shop");
        click("Shop", Qt::ControlModifier); // takes it out of the selection
        QCOMPARE(details()->session(), QString());
    }

    void aGroupIsNoSession()
    {
        add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        QCOMPARE(details()->session(), shop->key());
        QTest::mouseClick(view()->viewport(), Qt::LeftButton, Qt::NoModifier,
                          view()->visualRect(view()->model()->index(0, 0)).center());
        QCOMPARE(details()->session(), QString());
    }

    void severalKeepTheFirst()
    {
        add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        click("Site", Qt::ControlModifier);
        QCOMPARE(details()->session(), shop->key());
        click("Shop", Qt::ControlModifier);
        QCOMPARE(details()->session(), site->key());
    }

    // The selection goes with the row.
    void aSessionThatLeavesTheList()
    {
        add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        QCOMPARE(details()->session(), shop->key());
        live->data().setArchived(QStringList{shop->key()}, true);
        QTRY_COMPARE(rowOf(view(), "Shop"), -1);
        QCOMPARE(details()->session(), QString());
        QVERIFY(says("No session selected"));
    }

    // Without a choice it goes by every list, and shows what was selected last.
    void goesByAllLists()
    {
        const QString id = add({cell("a"), cell("b"), cell("d", {}, "details")});
        QVERIFY(says("No session selected"));
        click("Shop", {}, "a");
        QCOMPARE(details()->session(), shop->key());
        click("Site", {}, "b");
        QCOMPARE(details()->session(), site->key());
        click("Shop", {}, "a"); // selected there already
        QCOMPARE(details()->session(), shop->key());
        QCOMPARE(linkOf(id, "d"), QString());
    }

    // One that comes later counts too.
    void aListThatIsAdded()
    {
        const QString id = add({cell("a"), cell("d", {}, "details")});
        click("Shop", {}, "a");
        LayoutNode more = *window->store().layout(id);
        more.children.insert(more.children.begin(), cell("b"));
        more.sizes.assign(3, 1.0);
        window->store().setLayout(id, more);
        QCOMPARE(details()->session(), shop->key());
        click("Site", {}, "b");
        QCOMPARE(details()->session(), site->key());
    }

    // When the selection of one list ends, that of the other is still there.
    void theSelectionOfAnotherList()
    {
        add({cell("a"), cell("b"), cell("d", {}, "details")});
        click("Shop", {}, "a");
        click("Site", {}, "b");
        QCOMPARE(details()->session(), site->key());
        click("Site", Qt::ControlModifier, "b");
        QCOMPARE(details()->session(), shop->key());
        click("Shop", Qt::ControlModifier, "a");
        QCOMPARE(details()->session(), QString());
        QVERIFY(says("No session selected"));
    }

    // It leaves one list only, as a session that no longer needs input does.
    void aSessionThatLeavesOneOfTheLists()
    {
        add({cell("a"), cell("b", {{"archived", true}}), cell("d", {}, "details")});
        click("Shop", {}, "b");
        click("Shop", {}, "a");
        live->data().setArchived(QStringList{shop->key()}, true);
        QTRY_COMPARE(rowOf(view("a"), "Shop"), -1);
        QCOMPARE(details()->session(), shop->key());
    }

    void aNotificationForASelectedSession()
    {
        add({cell("a"), cell("b"), cell("d", {}, "details")});
        click("Shop", {}, "a");
        click("Site", {}, "b");
        list("a")->showSession(shop->key());
        QCOMPARE(details()->session(), shop->key());
    }

    void choosesOneList()
    {
        LayoutNode named = cell("c");
        named.panel->title = "Mine";
        const QString id = add({cell("a"), cell("b"), named, cell("d", {}, "details")});
        click("Shop", {}, "a");
        click("Site", {}, "b");
        QCOMPARE(details()->session(), site->key());

        QStringList names;
        choose(0, 1, &names);
        QCOMPARE(names, (QStringList{"All session lists", "Sessions (1)", "Sessions (2)", "Mine"}));
        QCOMPARE(linkOf(id, "d"), QStringLiteral("a"));
        QCOMPARE(details()->session(), shop->key()); // what is selected there already
        click("Shop", {}, "b");
        click("Site", {}, "b");
        QCOMPARE(details()->session(), shop->key());

        choose(1, 3);
        QCOMPARE(linkOf(id, "d"), QStringLiteral("c"));
        QCOMPARE(details()->session(), QString()); // nothing is selected in that one
        QVERIFY(says("No session selected"));

        choose(3, 0);
        const Panel *panel = layout::findPanel(*window->store().layout(id), "d");
        QVERIFY(!panel->settings.contains("list"));
        QVERIFY(!details()->session().isEmpty());
        click("Shop", {}, "b");
        QCOMPARE(details()->session(), shop->key());
    }

    // Without the chosen list it goes by the others, until Undo brings that one back.
    void withoutItsList()
    {
        const QString id = add({cell("a"), cell("b"), cell("d", {{"list", "a"}}, "details")});
        click("Site", {}, "b");
        QCOMPARE(details()->session(), QString());
        LayoutNode less = *window->store().layout(id);
        less.children.erase(less.children.begin());
        less.sizes.assign(2, 1.0);
        window->store().setLayout(id, less);
        QCOMPARE(details()->session(), site->key());
        choose(0, 0);
        QCOMPARE(linkOf(id, "d"), QStringLiteral("a"));
        window->store().undo(id);
        QCOMPARE(details()->session(), QString());
        click("Shop", {}, "a");
        QCOMPARE(details()->session(), shop->key());
    }

    void withoutAnyList()
    {
        const QString id = add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        window->store().setLayout(id, cell("d", {}, "details"));
        QCOMPARE(details()->session(), QString());
        QVERIFY(says("No session list"));
        window->store().undo(id);
        click("Shop");
        QCOMPARE(details()->session(), shop->key());
    }

    // With such a panel, the details do not open beside the list too.
    void inPlaceOfThoseBeside()
    {
        const QString id = add({cell("a", {{"details_beside", true}}), cell("d", {}, "details")});
        click("Shop");
        QCOMPARE(details()->session(), shop->key());
        QVERIFY(!side()->isOpen());
        window->store().setLayout(id, cell("a", {{"details_beside", true}}));
        click("Site");
        QTRY_COMPARE(side()->session(), site->key());
    }

    // A panel in a tab at the back shows nobody the details, so they open beside the list.
    void besideWhileItIsHidden()
    {
        const QString id = add({cell("a", {{"details_beside", true}}),
                                tabs({cell("x", {}, "activity"), cell("d", {}, "details")})});
        click("Shop");
        QVERIFY(side()->isVisible());
        QCOMPARE(side()->session(), shop->key());

        bringToFront(id, 1);
        QTRY_VERIFY(!side()->isOpen());
        QCOMPARE(details()->session(), shop->key());
        click("Site");
        QCOMPARE(details()->session(), site->key());
        QVERIFY(!side()->isOpen());

        bringToFront(id, 0);
        QVERIFY(!side()->isOpen()); // until the next click
        click("Shop");
        QCOMPARE(side()->session(), shop->key());
    }

    // The two are never in sight together. The list keeps its details while it is at the back.
    void inTheTabsOfTheList()
    {
        const QString id =
            add({cell("x", {}, "activity"),
                 tabs({cell("a", {{"details_beside", true}}), cell("d", {}, "details")})});
        click("Shop");
        QCOMPARE(side()->session(), shop->key());
        bringToFront(id, 1);
        QTRY_COMPARE(details()->session(), shop->key());
        bringToFront(id, 0);
        QTRY_VERIFY(side()->isVisible());
        QVERIFY(staysFalse([this] { return !side()->isOpen(); }, 100ms));
        QCOMPARE(side()->session(), shop->key());
    }

    // In a tab that nobody sees, it loads nothing until it is shown.
    void inAHiddenTab()
    {
        const QString id =
            add({cell("a"), tabs({cell("x", {}, "activity"), cell("d", {}, "details")})});
        click("Shop");
        QCOMPARE(details()->session(), QString());
        bringToFront(id, 1);
        QTRY_COMPARE(details()->session(), shop->key());
    }

    void aClickOnANotification()
    {
        live->windows.setSelectInList(
            [this](const QString &id) { return window->selectSession(id); });
        add({cell("a"), cell("d", {}, "details")});
        live->windows.show(site->key());
        QCOMPARE(details()->session(), site->key());
        QVERIFY(!windowNamed("sessionDetails"));
    }

    void opensAWindow()
    {
        add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        windowButton()->click();
        auto *opened = qobject_cast<SessionDetails *>(windowNamed("sessionDetails"));
        QVERIFY(opened);
        QCOMPARE(opened->session(), shop->key());
        QCOMPARE(details()->session(), shop->key());
        opened->close();
    }

    // Beside the rest where there is room, unless the settings say otherwise.
    void theTimeline()
    {
        window->resize(2200, 800);
        const QString id = add({cell("a"), cell("d", {}, "details")});
        click("Shop");
        const auto isUnder = [this] {
            return details()->findChild<QScrollArea *>("sessionInfo")->isAncestorOf(timeline());
        };
        const auto settings = [&] {
            return layout::findPanel(*window->store().layout(id), "d")->settings;
        };
        QTRY_VERIFY(timeline()->model()->rowCount() > 0);
        QVERIFY(details()->width() > 1000);
        QVERIFY(timeline()->isVisible());
        QVERIFY(!isUnder());

        setTimeline(true, false);
        QCOMPARE(settings(), (QJsonObject{{"timeline_beside", false}}));
        QTRY_VERIFY(timeline()->isVisible());
        QVERIFY(isUnder());

        setTimeline(false, false);
        QCOMPARE(settings(), (QJsonObject{{"timeline", false}, {"timeline_beside", false}}));
        QVERIFY(!timeline()->isVisible());
        QVERIFY(!says("Timeline"));
        // Neither another session nor another width brings it back.
        click("Site");
        QCOMPARE(details()->session(), site->key());
        QVERIFY(!timeline()->isVisible());
        window->resize(1000, 800);
        QTRY_VERIFY(details()->width() < 700);
        QVERIFY(!timeline()->isVisible());
        window->resize(2200, 800);
        QTRY_VERIFY(details()->width() > 1000);
        QVERIFY(!timeline()->isVisible());

        setTimeline(true, false);
        QTRY_VERIFY(timeline()->isVisible());
        QVERIFY(isUnder());
        setTimeline(true, true);
        QCOMPARE(settings(), QJsonObject());
        QTRY_VERIFY(timeline()->isVisible());
        QVERIFY(!isUnder());
        setTimeline(false, true);
        QVERIFY(!timeline()->isVisible());
        setTimeline(true, true);
        QTRY_VERIFY(timeline()->isVisible());
        QVERIFY(!isUnder());
    }

    // It keeps its session until it is unpinned. A second panel goes on with the selection.
    void aPinnedSession()
    {
        const QString id = add({cell("a"), cell("d", {}, "details"), cell("e", {}, "details")});
        QList<SessionDetailsPanel *> both = page()->findChildren<SessionDetailsPanel *>();
        QCOMPARE(both.size(), 2);
        std::ranges::sort(both, {}, [this](const SessionDetailsPanel *panel) {
            return panel->mapTo(page(), QPoint()).x();
        });
        SessionDetailsPanel *pinned = both[0];
        const SessionDetailsPanel *other = both[1];
        auto *button = pinned->headerWidget()->findChild<QToolButton *>("pinSession");
        QVERIFY(!button->isEnabled());
        pinned->setPinned(true); // nothing shows
        QVERIFY(!pinned->isPinned());

        click("Shop");
        button->click();
        QVERIFY(button->isChecked() && pinned->isPinned() && !other->isPinned());
        QTRY_COMPARE(pinOf(id, "d"), shop->key());
        click("Site");
        QCOMPARE(pinned->session(), shop->key());
        QCOMPARE(other->session(), site->key());
        click("Site", Qt::ControlModifier); // nothing is selected
        QCOMPARE(pinned->session(), shop->key());
        QCOMPARE(other->session(), QString());

        // It stays when the session leaves the list.
        live->data().setArchived(QStringList{shop->key()}, true);
        QTRY_COMPARE(rowOf(view(), "Shop"), -1);
        QCOMPARE(pinned->session(), shop->key());

        click("Site");
        button->click();
        QVERIFY(!button->isChecked() && !pinned->isPinned());
        QCOMPARE(pinned->session(), site->key());
        QTRY_COMPARE(pinOf(id, "d"), QString());
    }

    void pinsFromTheMenu()
    {
        add({cell("a"), cell("d", {}, "details")});
        const auto pin = [this](bool isEnabled, bool isChecked) {
            QMenu menu;
            details()->fillCellMenu(&menu);
            auto *action = menu.findChild<QAction *>("pinSession");
            QCOMPARE(action->isEnabled(), isEnabled);
            QCOMPARE(action->isChecked(), isChecked);
            action->trigger();
        };
        pin(false, false);
        click("Shop");
        pin(true, false);
        click("Site");
        QCOMPARE(details()->session(), shop->key());
        pin(true, true);
        QCOMPARE(details()->session(), site->key());
    }

    // As after a restart, and without any list.
    void aPinThatWasSaved()
    {
        add({cell("d", {{"pinned", shop->key()}}, "details")});
        QCOMPARE(details()->session(), shop->key());
        QVERIFY(details()->isPinned());
        add({cell("a"), cell("d", {{"pinned", site->key()}}, "details")});
        QCOMPARE(details()->session(), site->key());
        click("Shop");
        QCOMPARE(details()->session(), site->key());
    }

    // The collector does not have it any more.
    void aPinnedSessionThatIsGone()
    {
        const QString id = add({cell("a"), cell("d", {{"pinned", "claude:gone"}}, "details")});
        QTRY_VERIFY(!details()->isPinned());
        QVERIFY(says("No session selected"));
        QTRY_COMPARE(pinOf(id, "d"), QString());
        click("Shop");
        QCOMPARE(details()->session(), shop->key());
    }

    // The list only selects, as while the panel shows the selection.
    void aPinnedPanelIsStillInPlaceOfThoseBeside()
    {
        add({cell("a", {{"details_beside", true}}), cell("d", {}, "details")});
        click("Shop");
        details()->setPinned(true);
        click("Site");
        QVERIFY(staysFalse([this] { return side()->isOpen(); }, 100ms));
        QCOMPARE(details()->session(), shop->key());
    }

    // The copy goes by its own list.
    void inACopyOfTheDashboard()
    {
        const QString id = add({cell("a"), cell("b"), cell("d", {{"list", "b"}}, "details")});
        const QString copy = window->store().duplicate(id);
        const LayoutNode &made = *window->store().layout(copy);
        const Panel &list = *made.children[1].panel;
        QVERIFY(list.id != "b");
        QCOMPARE(made.children[2].panel->settings.value("list").toString(), list.id);
    }

private:
    static LayoutNode cell(const QString &id, const QJsonObject &settings = {},
                           const QString &type = "sessions")
    {
        LayoutNode node;
        node.panel = Panel{id, type, QString(), settings};
        return node;
    }
    static LayoutNode tabs(const std::vector<LayoutNode> &cells)
    {
        LayoutNode node;
        node.kind = LayoutNode::Kind::Tabs;
        node.children = cells;
        node.titles = {"One", "Two"};
        return node;
    }
    // One of the tabs that are the second part of the dashboard.
    void bringToFront(const QString &dashboard, int tab) const
    {
        LayoutNode turned = *window->store().layout(dashboard);
        turned.children[1].current = tab;
        window->store().setLayout(dashboard, turned);
    }
    QString add(const std::vector<LayoutNode> &cells)
    {
        Dashboard dashboard;
        dashboard.name = "Work";
        dashboard.layout.kind = LayoutNode::Kind::Split;
        dashboard.layout.children = cells;
        dashboard.layout.sizes.assign(cells.size(), 1.0);
        const QString id = window->store().add(dashboard);
        window->openDashboard(id);
        m_dashboard = id;
        return id;
    }
    QString linkOf(const QString &dashboard, const QString &panel) const
    {
        const Panel *found = layout::findPanel(*window->store().layout(dashboard), panel);
        return found ? found->settings.value("list").toString() : QString();
    }
    DashboardPage *page() const
    {
        for (DashboardPage *page : window->findChildren<DashboardPage *>()) {
            if (page->isVisible())
                return page;
        }
        return nullptr;
    }
    SessionDetailsPanel *details() const { return page()->findChild<SessionDetailsPanel *>(); }
    // The session list with this ID, or the first one. They are side by side.
    SessionListPanel *list(const QString &id = {}) const
    {
        QStringList ids;
        layout::forEachPanel(*window->store().layout(m_dashboard), [&ids](const Panel &panel) {
            if (panel.type == "sessions")
                ids << panel.id;
        });
        QList<SessionListPanel *> lists = page()->findChildren<SessionListPanel *>();
        std::ranges::sort(lists, {}, [this](const SessionListPanel *panel) {
            return panel->mapTo(page(), QPoint()).x();
        });
        return lists.value(std::max<qsizetype>(ids.indexOf(id), 0));
    }
    RowListView *view(const QString &id = {}) const
    {
        return list(id)->findChild<RowListView *>("sessionList");
    }
    SessionSide *side() const { return list()->findChild<SessionSide *>("sessionSide"); }
    QToolButton *windowButton() const
    {
        return details()->headerWidget()->findChild<QToolButton *>("detailsWindow");
    }
    void click(const QString &title, Qt::KeyboardModifiers modifiers = {},
               const QString &id = {}) const
    {
        QTest::mouseClick(view(id)->viewport(), Qt::LeftButton, modifiers,
                          middleOf(view(id), title));
    }
    // In "Edit Panel...", where the choice with the index `from` stands.
    void choose(int from, int to, QStringList *names = nullptr) const
    {
        inDialog("panelDialog", [&](QWidget *dialog) {
            auto *choice = dialog->findChild<QComboBox *>("sessionList");
            QCOMPARE(choice->currentIndex(), from);
            for (int i = 0; names && i < choice->count(); ++i)
                *names << choice->itemText(i);
            choice->setCurrentIndex(to);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        details()->edit();
    }
    QString pinOf(const QString &dashboard, const QString &panel) const
    {
        return layout::findPanel(*window->store().layout(dashboard), panel)
            ->settings.value("pinned")
            .toString();
    }
    RowListView *timeline() const { return details()->findChild<RowListView *>("timeline"); }
    void setTimeline(bool isShown, bool mayBeBeside) const
    {
        inDialog("panelDialog", [&](QWidget *dialog) {
            auto *shown = dialog->findChild<QCheckBox *>("showsTimeline");
            auto *beside = dialog->findChild<QCheckBox *>("timelineBeside");
            QCOMPARE(beside->isEnabled(), shown->isChecked());
            beside->setChecked(mayBeBeside);
            shown->setChecked(isShown);
            QCOMPARE(beside->isEnabled(), isShown);
            qobject_cast<QDialog *>(dialog)->accept();
        });
        details()->edit();
    }
    bool says(const QString &title) const
    {
        const auto labels = details()->findChildren<QLabel *>();
        return std::ranges::any_of(labels, [&](const QLabel *label) {
            return label->isVisible() && label->text().contains(title);
        });
    }

    std::unique_ptr<InMemoryPanels> live;
    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<Script> shop;
    std::unique_ptr<Script> site;
    std::unique_ptr<MainWindow> window;
    QString m_dashboard;
};

QTEST_MAIN(DetailsPanelTest)
#include "tst_detailspanel.moc"
