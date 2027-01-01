// The layouts of the session lists in dashboards that are exported and imported.
#include "mirante/dashboard/DashboardStore.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "ui/dashboard/DashboardFiles.h"
#include "ui/dashboard/ListLayouts.h"
#include "ui/dashboard/SessionDashboardRules.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <vector>

using namespace highraven;

namespace
{

mirante::Panel listOf(const QString &title, const QJsonObject &settings)
{
    mirante::Panel panel;
    panel.id = mirante::newId();
    panel.type = "sessions";
    panel.title = title;
    panel.settings = settings;
    return panel;
}

mirante::Dashboard dashboardOf(const QString &name, const std::vector<mirante::Panel> &panels)
{
    mirante::Dashboard dashboard;
    dashboard.name = name;
    dashboard.layout.kind = mirante::LayoutNode::Kind::Split;
    for (const mirante::Panel &panel : panels) {
        mirante::LayoutNode cell;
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
        store = std::make_unique<mirante::DashboardStore>(
            folder->filePath("dashboards"), sessionDashboardRules(), ensurePrivateFolder);
        store->load();
        layouts = std::make_unique<SessionLayouts>();
        QVERIFY(layouts->load(folder->filePath("layouts.json")).isEmpty());
    }

    void exportAndImport()
    {
        SessionLayoutSet set = layouts->set();
        const QString quiet = set.add("Quiet", {.summary = false});
        const QString plain = set.add("Plain", {.lastActivity = false});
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
                 (SessionLook{.lastActivity = false}));
        QCOMPARE(others.set().standard().id, "full");
        QVERIFY(QFile::exists(folder->filePath("other/layouts.json")));
    }

    // Another collector does not know the session that a panel is pinned to.
    void withoutThePins()
    {
        mirante::Panel details = listOf({}, {{"pinned", "claude:1"}, {"timeline", false}});
        details.type = "details";
        const mirante::Dashboard dashboard = dashboardOf("Main", {listOf({}, {}), details});
        const mirante::Dashboard exported = listlayouts::toExport(dashboard, layouts->set());
        QCOMPARE(exported.layout.children[1].panel->settings, (QJsonObject{{"timeline", false}}));
        QCOMPARE(dashboard.layout.children[1].panel->settings, details.settings);
    }

    // Of every dashboard, and only of its session lists. Nothing is for the default.
    void whatTheListsHaveChosen()
    {
        QVERIFY(listlayouts::chosenIn(*store).isEmpty());
        store->add(dashboardOf("Main", {listOf({}, {{"layout", "calm"}}), listOf({}, {})}));
        mirante::Panel other = listOf({}, {{"layout", "calm"}});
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

    // One without layouts, such as one written by hand: its lists follow the default here.
    void importWithoutLayouts()
    {
        const SessionLayoutSet before = layouts->set();
        const QString file = folder->filePath("plain.json");
        QFile target(file);
        QVERIFY(target.open(QIODevice::WriteOnly));
        target.write(QJsonDocument(mirante::dashboardToJson(dashboardOf("Plain", {listOf({}, {})})))
                         .toJson());
        target.close();
        QString error;
        const QString id = dashboardfiles::read(*store, layouts.get(), file, &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        QVERIFY(!listsOf(id).front().settings.contains("layout"));
        QCOMPARE(layouts->set(), before);
    }

private:
    std::vector<mirante::Panel> listsOf(const QString &dashboard) const
    {
        std::vector<mirante::Panel> panels;
        mirante::layout::forEachPanel(
            store->find(dashboard)->layout,
            [&panels](const mirante::Panel &panel) { panels.push_back(panel); });
        return panels;
    }
    // Of the layouts that its lists have.
    QStringList namesOf(const QString &dashboard) const
    {
        QStringList names;
        for (const mirante::Panel &panel : listsOf(dashboard)) {
            const SessionLayout *layout =
                layouts->set().find(panel.settings.value("layout").toString());
            names << (layout ? layout->name : QString());
        }
        return names;
    }

    std::unique_ptr<QTemporaryDir> folder;
    std::unique_ptr<mirante::DashboardStore> store;
    std::unique_ptr<SessionLayouts> layouts;
};

QTEST_GUILESS_MAIN(ListLayoutsTest)
#include "tst_listlayouts.moc"
