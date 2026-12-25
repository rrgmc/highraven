// The layouts of the session lists in dashboards: from the version before there were any, and in
// dashboards that are exported and imported.
#include "support/Wait.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/ListLayouts.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <vector>

using namespace highraven;

namespace
{

Panel listOf(const QString &title, const QJsonObject &settings)
{
    Panel panel;
    panel.id = newId();
    panel.type = "sessions";
    panel.title = title;
    panel.settings = settings;
    return panel;
}

Dashboard dashboardOf(const QString &name, const std::vector<Panel> &panels)
{
    Dashboard dashboard;
    dashboard.name = name;
    dashboard.layout.kind = LayoutNode::Kind::Split;
    for (const Panel &panel : panels) {
        LayoutNode cell;
        cell.panel = panel;
        dashboard.layout.children.push_back(cell);
        dashboard.layout.sizes.push_back(1);
    }
    return dashboard;
}

size_t builtIn()
{
    return SessionLayoutSet().layouts().size();
}

} // namespace

class ListLayoutsTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        folder = std::make_unique<QTemporaryDir>();
        store = std::make_unique<DashboardStore>(folder->filePath("dashboards"));
        store->load();
        layouts = std::make_unique<SessionLayouts>();
        QVERIFY(layouts->load(folder->filePath("layouts.json")).isEmpty());
    }

    // Every list looks as before, and the equal ones share a layout.
    void convertsWhatWasChosen()
    {
        const QJsonObject quiet{{"summaries", false}, {"tasks", false}, {"order", "title"}};
        const QString first = store->add(
            dashboardOf("Main", {listOf({}, {{"order", "title"}}), listOf("Quiet", quiet),
                                 listOf({}, {{"stripes", true}})}));
        QJsonObject same = quiet;
        same.insert("group", QJsonArray{"state"});
        const QString second = store->add(dashboardOf(
            "Other", {listOf("Later", same), listOf("Labels", {{"state_as_circle", false}}),
                      listOf("Quiet", {{"times", false}})}));
        const SessionLook inSettings{.state = SessionLook::Mark::Symbol,
                                     .title = SessionLook::Title::Below};
        const std::vector before{listsOf(first), listsOf(second)};

        listlayouts::convert(*store, *layouts, inSettings);
        QVERIFY(layouts->isConverted());
        QCOMPARE(namesOf(first), (QStringList{"Main", "Quiet", "Main 2"}));
        QCOMPARE(namesOf(second), (QStringList{"Quiet", "Labels", "Quiet 2"}));
        // That of File > Settings is the default, with the stripes of a new layout. A list had it.
        QCOMPARE(layouts->set().standard().name, "Main 2");
        QCOMPARE(layouts->set().standard().look, inSettings);

        const std::vector after{listsOf(first), listsOf(second)};
        for (size_t i = 0; i < before.size(); ++i) {
            for (size_t j = 0; j < before[i].size(); ++j) {
                QJsonObject settings = after[i][j].settings;
                const QString id = settings.take("layout").toString();
                QCOMPARE(layouts->set().find(id)->look,
                         lookOfSwitches(before[i][j].settings, inSettings));
                QCOMPARE(settings, before[i][j].settings); // for an older version
            }
        }

        // It is all in the files.
        DashboardStore again(folder->filePath("dashboards"));
        again.load();
        QCOMPARE(dashboardToJson(*again.find(first)), dashboardToJson(*store->find(first)));
        SessionLayouts read;
        QVERIFY(read.load(folder->filePath("layouts.json")).isEmpty());
        QVERIFY(read.isConverted());
        QCOMPARE(read.set().layouts().size(), layouts->set().layouts().size());
    }

    void fullWhenItIsThat()
    {
        const QString id = store->add(dashboardOf(
            "Main", {listOf("A", {{"stripes", true}}), listOf("B", {{"stripes", true}})}));
        listlayouts::convert(*store, *layouts, {});
        QCOMPARE(namesOf(id), (QStringList{"Full", "Full"}));
        QCOMPARE(layouts->set().layouts().size(), builtIn());
        QCOMPARE(layouts->set().standard().id, "full");
    }

    // Lists had no stripes at first, and stay so.
    void noStripesWhereThereWereNone()
    {
        const QString id = store->add(dashboardOf("Main", {listOf("A", {}), listOf("B", {})}));
        listlayouts::convert(*store, *layouts, {});
        QCOMPARE(namesOf(id), (QStringList{"A", "A"}));
        QCOMPARE(layouts->set().layouts().back().look, (SessionLook{.stripes = false}));
        QCOMPARE(layouts->set().standard().id, "full");
    }

    // With no list that has the choices of File > Settings, they still become the default.
    void defaultOfTheSettings()
    {
        listlayouts::convert(*store, *layouts, {.status = SessionLook::Mark::Symbol});
        QCOMPARE(layouts->set().standard().name, "From Settings");
        QCOMPARE(layouts->set().standard().look,
                 (SessionLook{.status = SessionLook::Mark::Symbol}));
    }

    // When it was cut off after the layouts were written, the next start ends it.
    void goesOnWhereItStopped()
    {
        const QString id = store->add(dashboardOf("Main", {listOf("A", {{"times", false}})}));
        listlayouts::convert(*store, *layouts, {});
        const SessionLayoutSet done = layouts->set();
        Panel old = listsOf(id).front();
        const QString chosen = old.settings.take("layout").toString();
        store->setPanel(id, old);
        listlayouts::convert(*store, *layouts, {});
        QCOMPARE(layouts->set(), done);
        QCOMPARE(listsOf(id).front().settings.value("layout").toString(), chosen);
    }

    void exportAndImport()
    {
        SessionLayoutSet set = layouts->set();
        const QString quiet = set.add("Quiet", {.summary = false});
        const QString plain = set.add("Plain", {.stripes = false});
        set.add("Unused", {.workingTime = false});
        set.setDefault(plain);
        layouts->change(set);
        const QString id = store->add(dashboardOf(
            "Main", {listOf({}, {{"layout", quiet}}), listOf({}, {{"layout", "full"}}),
                     listOf({}, {{"layout", quiet}}), listOf({}, {{"order", "title"}})}));
        const QString file = folder->filePath("mine.json");
        QString error;
        QVERIFY2(dashboardfiles::write(*store, layouts.get(), id, file, &error), qPrintable(error));
        QVERIFY(!listsOf(id).back().settings.contains("layout")); // only in the file

        // Here all of them are there.
        const QString copy = dashboardfiles::read(*store, layouts.get(), file, &error);
        QVERIFY2(!copy.isEmpty(), qPrintable(error));
        QCOMPARE(layouts->set(), set);
        QCOMPARE(namesOf(copy), (QStringList{"Quiet", "Full", "Quiet", "Plain"}));
        QVERIFY(!store->find(copy)->extra.contains("layouts"));

        // On another computer, two are missing. Its default stays.
        SessionLayouts others;
        QVERIFY(others.load(folder->filePath("other/layouts.json")).isEmpty());
        const QString there = dashboardfiles::read(*store, &others, file, &error);
        const auto lists = listsOf(there);
        QCOMPARE(others.set().layouts().size(), builtIn() + 2);
        QCOMPARE(others.set().find(lists[0].settings.value("layout").toString())->look,
                 (SessionLook{.summary = false}));
        QCOMPARE(others.set().find(lists[3].settings.value("layout").toString())->look,
                 (SessionLook{.stripes = false}));
        QCOMPARE(others.set().standard().id, "full");
        QVERIFY(QFile::exists(folder->filePath("other/layouts.json")));
    }

    // Of every dashboard, and only of its session lists. Nothing is for the default.
    void whatTheListsHaveChosen()
    {
        QVERIFY(listlayouts::chosenIn(*store).isEmpty());
        store->add(dashboardOf("Main", {listOf({}, {{"layout", "calm"}}), listOf({}, {})}));
        Panel other = listOf({}, {{"layout", "calm"}});
        other.type = "activity";
        store->add(dashboardOf("Other", {other, listOf({}, {{"layout", "gone"}})}));
        QStringList chosen = listlayouts::chosenIn(*store);
        chosen.sort();
        QCOMPARE(chosen, (QStringList{QString(), "calm", "gone"}));
    }

    // The built-in ones are on every computer, whatever they look like in its version.
    void exportOfABuiltInLayout()
    {
        const QString id = store->add(dashboardOf(
            "Main", {listOf({}, {{"layout", "calm"}}), listOf({}, {{"layout", "pull_requests"}})}));
        const QString file = folder->filePath("mine.json");
        QString error;
        QVERIFY2(dashboardfiles::write(*store, layouts.get(), id, file, &error), qPrintable(error));
        SessionLayouts others;
        const QString there = dashboardfiles::read(*store, &others, file, &error);
        QVERIFY2(!there.isEmpty(), qPrintable(error));
        QCOMPARE(others.set(), SessionLayoutSet());
        QCOMPARE(listsOf(there)[0].settings.value("layout").toString(), "calm");
        QCOMPARE(listsOf(there)[1].settings.value("layout").toString(), "pull_requests");
    }

    // A dashboard of a version without layouts looks as its switches say, and where they say
    // nothing, as the default layout here.
    void importFromAnOlderVersion()
    {
        SessionLayoutSet set = layouts->set();
        set.setDefault(set.add("Mine", {.state = SessionLook::Mark::Symbol, .stripes = true}));
        layouts->change(set);
        const Dashboard old =
            dashboardOf("Old", {listOf("Quiet", {{"context", false}}),
                                listOf({}, {{"state_as_circle", false}, {"stripes", true}})});
        const QString file = folder->filePath("old.json");
        QFile target(file);
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.write(QJsonDocument(dashboardToJson(old)).toJson());
        target.close();
        QString error;
        const QString id = dashboardfiles::read(*store, layouts.get(), file, &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        QCOMPARE(namesOf(id), (QStringList{"Quiet", "Full"}));
        QCOMPARE(layouts->set().find(listsOf(id)[0].settings.value("layout").toString())->look,
                 (SessionLook{.state = SessionLook::Mark::Symbol,
                              .context = SessionLook::Context::Hidden,
                              .stripes = false}));
        QCOMPARE(listsOf(id)[0].settings.value("context"), QJsonValue(false));
    }

    // The default layout is one of those that move in memory when a list gets a new one.
    void everyListOfAnOlderVersionFollowsTheDefault()
    {
        using Mark = SessionLook::Mark;
        const SessionLook mine{
            .state = Mark::Symbol, .status = Mark::Symbol, .title = SessionLook::Title::Below};
        SessionLayoutSet before = layouts->set();
        before.setDefault(before.add("Mine", mine));
        SessionLayoutSet set = before; // a copy has no room to spare, so the next one moves them
        const std::vector<QJsonObject> switches{
            {{"context", false}}, {{"tasks", false}}, {{"pulls", false}}, {{"times", false}}};
        std::vector<Panel> lists;
        for (const QJsonObject &one : switches)
            lists.push_back(listOf({}, one));
        Dashboard old = dashboardOf("Old", lists);
        listlayouts::adopt(old, set, set.standard().look);
        std::vector<SessionLook> looks;
        layout::forEachPanel(old.layout, [&](const Panel &panel) {
            looks.push_back(set.find(panel.settings.value("layout").toString())->look);
        });
        QCOMPARE(looks.size(), switches.size());
        for (const SessionLook &look : looks) {
            QCOMPARE(look.state, mine.state);
            QCOMPARE(look.status, mine.status);
            QCOMPARE(look.title, mine.title);
        }
    }

private:
    std::vector<Panel> listsOf(const QString &dashboard) const
    {
        std::vector<Panel> panels;
        layout::forEachPanel(store->find(dashboard)->layout,
                             [&panels](const Panel &panel) { panels.push_back(panel); });
        return panels;
    }
    // Of the layouts that its lists have.
    QStringList namesOf(const QString &dashboard) const
    {
        QStringList names;
        for (const Panel &panel : listsOf(dashboard)) {
            const SessionLayout *layout =
                layouts->set().find(panel.settings.value("layout").toString());
            names << (layout ? layout->name : QString());
        }
        return names;
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<DashboardStore> store;
    std::unique_ptr<SessionLayouts> layouts;
};

QTEST_GUILESS_MAIN(ListLayoutsTest)
#include "tst_listlayouts.moc"
