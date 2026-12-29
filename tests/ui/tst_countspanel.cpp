// The panel with the counts of the groups: what it counts, and where each view puts it.
#include "InMemorySessionPanelFixture.h"
#include "ui/data/PanelSettings.h"
#include "ui/panels/SessionCountsPanel.h"
#include "ui/rows/CountsBoard.h"
#include "ui/sessions/GroupEditor.h"
#include "ui/sessions/PanelSettingsDialog.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QJsonArray>
#include <QMenu>
#include <QScrollBar>
#include <QSet>
#include <QSignalSpy>

#include <algorithm>
#include <memory>
#include <vector>

using namespace highraven;
using namespace highraven::testing;

using Shape = CountsBoard::Placed::Shape;

// Of "example/shop", "First" needs input and "Second" works. Of "example/site", "Third" is idle.
class CountsPanelTest : public InMemorySessionPanelFixture
{
    Q_OBJECT

private slots:
    void countsEachGroup()
    {
        startCounts({{"group", QJsonArray{"project", "state"}}});
        QCOMPARE(panel->counts(), QStringLiteral("3 · 1 needs input"));
        QCOMPARE(namesOf(Shape::Name), (QStringList{"shop 2", "site 1"}));
        QCOMPARE(ofShape(Shape::Box).size(), std::size_t(3));
        QStringList around;
        for (const CountsBoard::Placed &box : ofShape(Shape::Box))
            around << box.around;
        QCOMPARE(around, (QStringList{"example/shop", "example/shop", "example/site"}));
        QVERIFY(itemNamed("example/shop: 2 sessions"));
        QVERIFY(itemNamed("example/shop: 2 sessions")->toolTip().contains("1 needs input"));

        // Another session comes, and one goes.
        Script more("more", "example/site");
        live->board().apply({more.start(live->now())});
        live->board().setArchived(two->key(), true);
        QCOMPARE(namesOf(Shape::Name), (QStringList{"shop 1", "site 2"}));
    }

    // Unlike in the session list, where such a group goes to the top.
    void keepsItsPlaceWhenItNeedsInput()
    {
        startCounts({{"group", QJsonArray{"project"}}});
        const QStringList before = namesOf(Shape::Box);
        QCOMPARE(before, (QStringList{"shop 2", "site 1"}));
        live->board().apply({three->turn(live->now()), three->question(live->now(), "Which?")});
        live->board().apply({one->turn(live->now()), two->turn(live->now())});
        QCOMPARE(namesOf(Shape::Box), before);
    }

    void filtersAsTheListDoes()
    {
        startCounts(
            {{"group", QJsonArray{"project"}}, {"filter", only("project", "example/shop")}});
        QCOMPARE(namesOf(Shape::Box), QStringList{"shop 2"});
        panel->setOuterFilters(only("project", "example/site"), {});
        QVERIFY(board()->arranged().items.empty());
        QCOMPARE(panel->counts(), QString());
        panel->setSettings({{"group", QJsonArray{"project"}}, {"dashboard_filter", false}});
        QCOMPARE(namesOf(Shape::Box), (QStringList{"shop 2", "site 1"}));

        addOldProject();
        QCOMPARE(ofShape(Shape::Box).size(), std::size_t(2));
        panel->setSettings({{"group", QJsonArray{"project"}},
                            {"dashboard_filter", false},
                            {"archived", true},
                            {"archived_only", true}});
        QTRY_COMPARE(namesOf(Shape::Box), QStringList{"try 1"});
    }

    void withoutGroups()
    {
        startCounts({{"group", QJsonArray()}});
        QCOMPARE(namesOf(Shape::Box), QStringList{"All sessions 3"});
        QMenu menu;
        QCOMPARE(board()->arranged().items.front().group.path, QString());
    }

    // Whatever the view, the groups and the width, nothing is left empty at the right, and nothing
    // lies on anything else.
    void usesTheWholeWidth_data()
    {
        QTest::addColumn<QString>("view");
        QTest::addColumn<QStringList>("group");
        for (const char *view : {"boxes", "lines", "cards", "table"}) {
            for (const QStringList &group :
                 {QStringList{"project"}, QStringList{"project", "state"},
                  QStringList{"machine", "project", "state"}})
                QTest::addRow("%s, %d levels", view, int(group.size()))
                    << QString::fromLatin1(view) << group;
        }
    }
    void usesTheWholeWidth()
    {
        QFETCH(const QString, view);
        QFETCH(const QStringList, group);
        startCounts({{"group", QJsonArray::fromStringList(group)}, {"view", view}});
        for (const int width : {220, 480, 1100}) {
            panel->resize(width, 400);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
            const CountsBoard::Arranged &arranged = board()->arranged();
            QVERIFY(!arranged.items.empty());
            if (view != "table") // which scrolls when it is too narrow
                QCOMPARE(arranged.size.width(), board()->viewport()->width());
            int right = 0;
            for (const CountsBoard::Placed &item : arranged.items) {
                right = std::max(right, item.rect.right());
                QVERIFY(item.rect.width() > 0 && item.rect.height() > 0);
                QVERIFY(QRect(QPoint(), arranged.size).contains(item.rect));
                for (const CountsBoard::Placed &other : arranged.items)
                    QVERIFY(&other == &item || !other.rect.intersects(item.rect));
            }
            // At most the margin of the board and that of a card.
            QVERIFY(arranged.size.width() - right <= 20);
        }
    }

    // A column for each innermost group, and a dot where a project has none.
    void table()
    {
        startCounts({{"group", QJsonArray{"project", "state"}}, {"view", "table"}});
        const auto columns = ofShape(Shape::Column);
        QCOMPARE(columns.size(), std::size_t(3));
        QCOMPARE(ofShape(Shape::Cell).size(), std::size_t(3));
        QCOMPARE(board()->arranged().blanks.size(), std::size_t(3));
        for (const CountsBoard::Placed &cell : ofShape(Shape::Cell)) {
            const auto column =
                std::ranges::find_if(columns, [&](const CountsBoard::Placed &heading) {
                    return heading.group.value == cell.group.value;
                });
            QVERIFY(column != columns.end());
            QCOMPARE(cell.rect.left(), column->rect.left());
            QCOMPARE(cell.rect.right(), column->rect.right());
        }
    }

    // As long as about 8 letters of each name show. Each group decides for itself.
    void boxesStayInOneLine_data()
    {
        QTest::addColumn<QString>("view");
        for (const char *view : {"boxes", "lines", "cards"})
            QTest::newRow(view) << QString::fromLatin1(view);
    }
    void boxesStayInOneLine()
    {
        QFETCH(const QString, view);
        QList<Event> events;
        for (const char *name : {"harbor", "lighthouse keepers", "meadow", "orchard"}) {
            others.push_back(std::make_unique<Script>(name, "example/" + QString(name)));
            events.append(others.back()->start(live->now()));
        }
        live->board().apply(events);
        startCounts({{"group", QJsonArray{"machine", "project"}}, {"view", view}});
        const auto lines = [this] {
            QSet<int> tops;
            for (const CountsBoard::Placed &box : boxes())
                tops.insert(box.rect.top());
            return tops.size();
        };
        const RowStyle &style = board()->rowStyle();
        const int longest = style.width("lighthouse keepers", Look::Small);
        const auto resize = [this](int width) {
            panel->resize(width, 600);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        };
        bool wasCut = false;
        int narrowest = 0;
        for (int width = 1600; width > 200 && narrowest == 0; width -= 10) {
            resize(width);
            if (lines() > 1)
                narrowest = width;
            else
                wasCut |= boxes().front().rect.width() < longest;
        }
        QVERIFY(wasCut);
        QVERIFY(narrowest > 0);
        for (const CountsBoard::Placed &box : boxes()) // whole names again
            QVERIFY(box.rect.width() > longest);
        for (const QWidget *item : board()->widget()->findChildren<QWidget *>()) {
            if (item->accessibleName().contains("lighthouse"))
                QVERIFY(item->toolTip().contains("example/lighthouse keepers"));
        }
    }

    void eachGroupHasItsOwnLines()
    {
        QList<Event> events;
        for (int i = 0; i < 9; ++i) {
            const QString name = "warehouse " + QString::number(i);
            others.push_back(std::make_unique<Script>(name, "example/" + name));
            Event event = others.back()->start(live->now());
            event.machine = "other";
            events.append(event);
        }
        live->board().apply(events);
        startCounts({{"group", QJsonArray{"machine", "project"}}});
        panel->resize(420, 600);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
        QHash<QString, QSet<int>> tops;
        for (const CountsBoard::Placed &box : boxes())
            tops[box.around.front()].insert(box.rect.top());
        QCOMPARE(tops.size(), 2);
        QVERIFY(tops.take("other").size() > 1);
        QCOMPARE(tops.begin()->size(), 1);
    }

    // As in the pills. The full names are in the tooltips.
    void shortNamesOfProjects()
    {
        live->board().setLook(
            {"project", "example/shop", {.shows = PillLook::Shows::Text, .text = "Web"}});
        startCounts({{"group", QJsonArray{"project"}}});
        QTRY_COMPARE(namesOf(Shape::Box), (QStringList{"site 1", "Web 2"}));
        QVERIFY(itemNamed("example/shop: 2 sessions"));
    }

    void threeLevelsHaveHeadings()
    {
        startCounts({{"group", QJsonArray{"machine", "project", "state"}}});
        QCOMPARE(ofShape(Shape::Heading).size(), std::size_t(1));
        QCOMPARE(ofShape(Shape::Heading).front().group.count, 3);
        QCOMPARE(ofShape(Shape::Box).front().around.size(), 2);
    }

    // In the menu of the panel, and kept.
    void choosesTheView()
    {
        startCounts({{"group", QJsonArray{"project", "state"}}});
        QSignalSpy saved(panel.get(), &PanelWidget::settingsChanged);
        QMenu menu;
        panel->fillCellMenu(&menu);
        QVERIFY(actionOf(menu, "Large boxes")->isChecked());
        QVERIFY(!panel->settings().contains("view"));
        actionOf(menu, "Table")->trigger();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(panel->settings().value("view").toString(), QStringLiteral("table"));
        QVERIFY(!ofShape(Shape::Cell).empty());
    }

    void groupMenu()
    {
        startCounts({{"group", QJsonArray{"project"}}});
        QMenu menu;
        static_cast<SessionCountsPanel *>(panel.get())
            ->fillMenu(&menu, ofShape(Shape::Box).front().group);
        QVERIFY(menu.findChild<QMenu *>("projectCategoryMenu"));
        QVERIFY(menu.findChild<QMenu *>("groupColorMenu"));
    }

    void dialog()
    {
        startCounts({{"group", QJsonArray{"project", "state"}}, {"later", 1}});
        QList<GroupLevel> before;
        inDialog("panelSettingsDialog", [&](QWidget *shown) {
            before = shown->findChild<GroupEditor *>()->group();
            auto *view = shown->findChild<QComboBox *>("countsView");
            view->setCurrentIndex(view->findText("Cards"));
            shown->findChild<QCheckBox *>("centered")->click();
            shown->findChild<QCheckBox *>("groupIcons")->click();
            qobject_cast<QDialog *>(shown)->accept();
        });
        panel->edit();
        QCOMPARE(before, (QList<GroupLevel>{GroupLevel::Project, GroupLevel::State}));
        QCOMPARE(panel->settings().value("view").toString(), QStringLiteral("cards"));
        QCOMPARE(panel->settings().value("centered").toBool(), true);
        QVERIFY(board()->isCentered());
        QCOMPARE(panel->settings().value("group_icons").toBool(), true);
        QVERIFY(board()->hasIcons());
        QCOMPARE(panel->settings().value("later").toInt(), 1); // of a newer version
        QCOMPARE(board()->arranged().cards.size(), std::size_t(2));
    }

    // The one that was chosen, or the logo of an agent. A group without one has its name alone.
    void icons()
    {
        startCounts({{"group", QJsonArray{"project"}}});
        const auto iconsOf = [this](Shape shape) {
            QStringList icons;
            for (const CountsBoard::Placed &item : ofShape(shape))
                icons << (!item.icon                         ? QStringLiteral("none")
                          : item.icon->chosenIcon.isEmpty() ? QStringLiteral("own")
                                                            : item.icon->chosenIcon);
            return icons;
        };
        const auto choose = [this](const char *field, const char *value, const char *icon) {
            live->board().setLook({field, value, {.icon = icon, .text = {}}});
        };
        choose("project", "example/shop", "lucide:store");
        choose("project", "example/site", "lucide:of-a-newer-version");
        QTRY_COMPARE(live->data().looks().size(), 2);
        QCOMPARE(iconsOf(Shape::Box), (QStringList{"none", "none"})); // it is off at first
        const QImage without = board()->grab().toImage();
        panel->setSettings({{"group", QJsonArray{"project"}}, {"group_icons", true}});
        QCOMPARE(iconsOf(Shape::Box), (QStringList{"lucide:store", "none"}));
        QVERIFY(board()->grab().toImage() != without);
        // It follows what is chosen.
        choose("project", "example/site", "lucide:globe");
        QTRY_COMPARE(iconsOf(Shape::Box), (QStringList{"lucide:store", "lucide:globe"}));

        // Also in the names over the boxes, and a state has none.
        panel->setSettings({{"group", QJsonArray{"project", "state"}}, {"group_icons", true}});
        QCOMPARE(iconsOf(Shape::Name), (QStringList{"lucide:store", "lucide:globe"}));
        QCOMPARE(iconsOf(Shape::Box), (QStringList{"none", "none", "none"}));
        panel->setSettings({{"group", QJsonArray{"agent"}}, {"group_icons", true}});
        QCOMPARE(iconsOf(Shape::Box), QStringList{"own"});
        panel->setSettings({{"group", QJsonArray{"machine"}}, {"group_icons", true}});
        QCOMPARE(iconsOf(Shape::Box), QStringList{"none"});
        panel->setSettings({{"group", QJsonArray()}, {"group_icons", true}});
        QCOMPARE(iconsOf(Shape::Box), QStringList{"none"});
    }

    void settingsComeBack()
    {
        SessionCountsSettings settings;
        settings.filterFrom = "other";
        settings.group = {GroupLevel::Machine, GroupLevel::Status};
        settings.view = CountsView::Lines;
        settings.archived = true;
        const SessionCountsSettings read = SessionCountsSettings::fromJson(settings.toJson());
        QCOMPARE(read.filterFrom, settings.filterFrom);
        QCOMPARE(read.group, settings.group);
        QCOMPARE(read.view, settings.view);
        QVERIFY(read.archived && !read.onlyArchived);
        const SessionCountsSettings first = SessionCountsSettings::fromJson({});
        QCOMPARE(first.view, CountsView::Boxes);
        QVERIFY(!first.centered && !first.groupIcons);
        QCOMPARE(first.group, (QList<GroupLevel>{GroupLevel::Project, GroupLevel::State}));
    }

private:
    void startCounts(const QJsonObject &settings)
    {
        QVERIFY(live->connect());
        panel = live->make("counts", settings);
        show();
    }
    std::vector<CountsBoard::Placed> boxes() const
    {
        std::vector<CountsBoard::Placed> found = ofShape(Shape::Box);
        return found.empty() ? ofShape(Shape::Line) : found;
    }
    CountsBoard *board() const { return panel->findChild<CountsBoard *>("countsBoard"); }
    std::vector<CountsBoard::Placed> ofShape(Shape shape) const
    {
        std::vector<CountsBoard::Placed> found;
        for (const CountsBoard::Placed &item : board()->arranged().items) {
            if (item.shape == shape)
                found.push_back(item);
        }
        return found;
    }
    // With their counts.
    QStringList namesOf(Shape shape) const
    {
        QStringList names;
        for (const CountsBoard::Placed &item : ofShape(shape))
            names << item.group.label + ' ' + QString::number(item.group.count);
        return names;
    }
    const QWidget *itemNamed(const QString &name) const
    {
        for (const QWidget *item : board()->widget()->findChildren<QWidget *>()) {
            if (item->isVisible() && item->accessibleName() == name)
                return item;
        }
        return nullptr;
    }
    static QJsonObject only(const QString &field, const QString &value)
    {
        return {{field, QJsonObject{{"include", QJsonArray{value}}}}};
    }

    std::vector<std::unique_ptr<Script>> others;
};

QTEST_MAIN(CountsPanelTest)
#include "tst_countspanel.moc"
