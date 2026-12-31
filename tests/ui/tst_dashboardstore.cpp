// The dashboards and their files: reading, writing, order, undo, and what a file may hold.
#include "FakePanels.h"
#include "platform/core/PrivateFiles.h"
#include "support/Wait.h"
#include "ui/dashboard/DashboardStore.h"
#include "ui/dashboard/SessionDashboardRules.h"
#include "ui/dashboard/UiState.h"

#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>

using namespace highraven;

namespace
{

Dashboard dashboard(const QString &name, const LayoutNode &layout = {})
{
    Dashboard result;
    result.name = name;
    result.layout = layout;
    return result;
}

QStringList names(const DashboardStore &store)
{
    QStringList result;
    for (const Dashboard &dashboard : store.dashboards())
        result << dashboard.name;
    return result;
}

QStringList panelIds(const LayoutNode &tree)
{
    QStringList ids;
    layout::forEachPanel(tree, [&ids](const Panel &panel) { ids << panel.id; });
    return ids;
}

void write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(data);
}

QByteArray read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class DashboardStoreTest : public QObject
{
    Q_OBJECT

private slots:
    void init()
    {
        temporary = std::make_unique<QTemporaryDir>();
        folder = temporary->filePath(QStringLiteral("ui/dashboards"));
    }

    void savesAndLoads()
    {
        QString first;
        {
            DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
            store.load();
            QVERIFY(store.dashboards().empty());
            LayoutNode tree = splitOf({panelCell("a"), panelCell("b")});
            tree.children[0].panel->settings.insert("filter", "x");
            tree.children[0].panel->title = "Mine";
            first = store.add(dashboard("One", tree));
            store.add(dashboard("Two"));
            store.setDetails(first, "First", "#4a7bd0");
        } // written when it goes
        QVERIFY(isPrivate(folder));

        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        store.load();
        QCOMPARE(store.unreadable(), QStringList());
        QCOMPARE(names(store), (QStringList{"First", "Two"}));
        const Dashboard *loaded = store.find(first);
        QVERIFY(loaded);
        QCOMPARE(loaded->color, QStringLiteral("#4a7bd0"));
        const Panel *panel = layout::findPanel(loaded->layout, "a");
        QVERIFY(panel);
        QCOMPARE(panel->title, QStringLiteral("Mine"));
        QCOMPARE(panel->settings.value("filter").toString(), QStringLiteral("x"));
    }

    void writesAMomentLater()
    {
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        const QString id = store.add(dashboard("One"));
        const QString file = folder + '/' + id + ".json";
        QVERIFY(!QFile::exists(file));
        QTRY_VERIFY(QFile::exists(file));
        store.remove(id);
        QVERIFY(!QFile::exists(file));
        QVERIFY(store.flush());
        QVERIFY(!QFile::exists(file));
    }

    void order()
    {
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        QStringList ids;
        for (const char *name : {"A", "B", "C", "D"})
            ids << store.add(dashboard(name));
        QSignalSpy spy(&store, &DashboardStore::orderChanged);
        // B is not among the tabs, so it stays where it is.
        store.reorder({ids[3], ids[0], ids[2]});
        QCOMPARE(names(store), (QStringList{"D", "B", "A", "C"}));
        QCOMPARE(spy.count(), 1);
        store.reorder({ids[3], ids[0], ids[2]});
        QCOMPARE(spy.count(), 1);
        store.flush();

        DashboardStore again(folder, sessionDashboardRules(), ensurePrivateFolder);
        again.load();
        QCOMPARE(names(again), (QStringList{"D", "B", "A", "C"}));
    }

    // What this version does not know is written back.
    void keepsWhatItDoesNotKnow()
    {
        QVERIFY(ensurePrivateFolder(folder));
        const QByteArray json =
            "{\"version\":1,\"id\":\"x\",\"name\":\"N\",\"order\":0,\"pinned\":true,"
            "\"layout\":{\"type\":\"cell\",\"zoom\":2,\"panel\":{\"id\":\"p\",\"type\":\"future\","
            "\"settings\":{\"deep\":[1,{\"a\":null}]},\"badge\":\"new\"}}}";
        write(folder + "/x.json", json);
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        store.load();
        QCOMPARE(names(store), QStringList{"N"});
        store.setDetails("x", "M", {});
        QVERIFY(store.flush());
        QJsonObject expected = QJsonDocument::fromJson(json).object();
        expected.insert("name", "M");
        QCOMPARE(QJsonDocument::fromJson(read(folder + "/x.json")).object(), expected);
    }

    void leavesBadFilesAlone()
    {
        QGuiApplication::setApplicationDisplayName("High Raven"); // as the app does
        QVERIFY(ensurePrivateFolder(folder));
        const QMap<QString, QByteArray> files{
            {"broken.json", "{\"version\":1,"},
            {"other.json", "{\"version\":1}"},
            {"newer.json", "{\"version\":2,\"name\":\"N\",\"layout\":{\"type\":\"cell\"}}"},
            {"a b.json", "{\"version\":1,\"name\":\"N\",\"layout\":{\"type\":\"cell\"}}"},
        };
        for (auto it = files.begin(); it != files.end(); ++it)
            write(folder + '/' + it.key(), it.value());
        {
            DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
            store.load();
            QVERIFY(store.dashboards().empty());
            QCOMPARE(store.unreadable().size(), files.size());
            QVERIFY2(
                store.unreadable().contains("newer.json: A newer version of High Raven made it."),
                qPrintable(store.unreadable().join('\n')));
            Dashboard taken = dashboard("New");
            taken.id = "broken"; // must not land on the file
            QVERIFY(store.add(taken) != "broken");
        }
        for (auto it = files.begin(); it != files.end(); ++it)
            QCOMPARE(read(folder + '/' + it.key()), it.value());
    }

    void repairsIds()
    {
        QVERIFY(ensurePrivateFolder(folder));
        const QByteArray json =
            "{\"version\":1,\"id\":\"one\",\"name\":\"N\",\"layout\":{\"type\":\"split\","
            "\"children\":[{\"type\":\"cell\",\"panel\":{\"id\":\"p\",\"type\":\"alpha\"}},"
            "{\"type\":\"cell\",\"panel\":{\"id\":\"p\",\"type\":\"alpha\"}},"
            "{\"type\":\"cell\",\"panel\":{\"type\":\"alpha\"}}]}}";
        write(folder + "/one.json", json);
        write(folder + "/copy.json", json); // a copy made in the file manager
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        store.load();
        QCOMPARE(store.dashboards().size(), std::size_t(2));
        QVERIFY(store.find("one") && store.find("copy"));
        const QStringList ids = panelIds(store.find("one")->layout);
        QCOMPARE(ids.size(), 3);
        QCOMPARE(ids[0], QStringLiteral("p"));
        QCOMPARE(QSet<QString>(ids.begin(), ids.end()).size(), 3);
        QVERIFY(!ids.contains(QString()));
    }

    void importGivesNewIds()
    {
        Dashboard original = dashboard("One", splitOf({panelCell("a"), panelCell("b")}));
        original.id = "original";
        const QByteArray json = QJsonDocument(dashboardToJson(original)).toJson();
        const std::optional<Dashboard> read = dashboardFromJson(json, sessionDashboardRules());
        QVERIFY(read);
        const Dashboard copy = withNewIds(*read, sessionDashboardRules());
        QVERIFY(copy.id != original.id);
        QCOMPARE(copy.name, original.name);
        QCOMPARE(panelIds(copy.layout).size(), 2);
        for (const QString &id : panelIds(copy.layout))
            QVERIFY(id != "a" && id != "b");

        QString error;
        QVERIFY(!dashboardFromJson("[]", sessionDashboardRules(), &error));
        QVERIFY(!error.isEmpty());
    }

    // The app may have nothing to convert, so with other rules: every dashboard goes through them.
    void convertsWhatItLoads()
    {
        QVERIFY(ensurePrivateFolder(folder));
        write(folder + "/old.json", "{\"version\":1,\"name\":\"N\",\"filter\":{\"was\":1},"
                                    "\"layout\":{\"type\":\"cell\",\"panel\":{\"id\":\"p\","
                                    "\"type\":\"alpha\",\"settings\":{\"was\":2}}}}");
        const FakeRules rules;
        DashboardStore store(folder, rules, ensurePrivateFolder);
        store.load();
        const Dashboard *found = store.find("old");
        QVERIFY(found);
        QCOMPARE(found->filter, (QJsonObject{{"is", 1}}));
        QCOMPARE(found->layout.panel->settings, (QJsonObject{{"is", 2}}));
    }

    void duplicates()
    {
        QString copy;
        {
            DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
            store.load();
            Dashboard work = dashboard("Work", splitOf({panelCell("a"), panelCell("b")}));
            work.color = "#4a7bd0";
            work.filter = {{"account", QJsonObject{{"include", QJsonArray{"office"}}}}};
            const QString id = store.add(work);
            store.add(dashboard("Other"));
            store.add(dashboard("Last"));
            Panel changed = *layout::findPanel(*store.layout(id), "a");
            changed.settings = {{"later", 1}};
            store.setPanel(id, changed);

            copy = store.duplicate(id);
            QCOMPARE(names(store), (QStringList{"Work", "Work 2", "Other", "Last"}));
            const Dashboard made = *store.find(copy);
            QCOMPARE(made.color, work.color);
            QCOMPARE(made.filter, work.filter);
            const QStringList ids = panelIds(made.layout);
            QCOMPARE(ids.size(), 2);
            QVERIFY(!ids.contains("a") && !ids.contains("b"));
            const Panel *panel = layout::findPanel(made.layout, ids[0]);
            QCOMPARE(panel->settings, changed.settings);

            store.duplicate(copy);
            QCOMPARE(names(store), (QStringList{"Work", "Work 2", "Work 3", "Other", "Last"}));
            store.duplicate(store.dashboards().back().id);
            QCOMPARE(names(store).last(), QStringLiteral("Last 2"));
            QCOMPARE(store.duplicate("gone"), QString());

            // Each has its own panels and filter.
            store.setFilter(copy, {});
            QCOMPARE(store.find(id)->filter, work.filter);
        }
        DashboardStore again(folder, sessionDashboardRules(), ensurePrivateFolder);
        again.load();
        QCOMPARE(names(again),
                 (QStringList{"Work", "Work 2", "Work 3", "Other", "Last", "Last 2"}));
        QCOMPARE(again.find(copy)->name, QStringLiteral("Work 2"));
    }

    void undo()
    {
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        const QString id = store.add(dashboard("One", splitOf({panelCell("a"), panelCell("b")})));
        QVERIFY(!store.canUndo(id));
        QSignalSpy spy(&store, &DashboardStore::layoutChanged);

        store.setLayout(id, layout::removeNode(*store.layout(id), {1}));
        QCOMPARE(panelIds(*store.layout(id)), QStringList{"a"});
        // A change of a panel is no step, and undoing keeps it.
        Panel a = *layout::findPanel(*store.layout(id), "a");
        a.settings.insert("filter", "now");
        store.setPanel(id, a);
        QCOMPARE(spy.count(), 2);
        store.setPanel(id, a);
        QCOMPARE(spy.count(), 2);

        store.undo(id);
        QCOMPARE(panelIds(*store.layout(id)), (QStringList{"a", "b"}));
        const Panel *kept = layout::findPanel(*store.layout(id), "a");
        QCOMPARE(kept->settings.value("filter").toString(), QStringLiteral("now"));
        QVERIFY(!store.canUndo(id));
        QVERIFY(store.canRedo(id));
        store.redo(id);
        QCOMPARE(panelIds(*store.layout(id)), QStringList{"a"});

        // A new edit ends what could be redone.
        store.undo(id);
        store.setLayout(id, layout::emptyLayout());
        QVERIFY(!store.canRedo(id));
        // With nothing to undo, nothing happens.
        store.undo(id);
        store.undo(id);
        QCOMPARE(panelIds(*store.layout(id)), (QStringList{"a", "b"}));
    }

    void theCurrentTabIsNoStep()
    {
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        LayoutNode tabs;
        tabs.kind = LayoutNode::Kind::Tabs;
        tabs.children = {panelCell("a"), panelCell("b")};
        tabs.titles = {"A", "B"};
        const QString id = store.add(dashboard("One", tabs));
        store.setLayout(id, layout::setCurrentTab(tabs, {}, 1));
        QCOMPARE(store.layout(id)->current, 1);
        QVERIFY(!store.canUndo(id));
        store.setLayout(id, layout::renameTab(*store.layout(id), {}, 0, "Z"));
        QVERIFY(store.canUndo(id));
    }

    // A panel moved between dashboards is undone in both.
    void undoAcrossDashboards()
    {
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        const QString from =
            store.add(dashboard("From", splitOf({panelCell("a"), panelCell("b")})));
        const QString to = store.add(dashboard("To", panelCell("c")));
        store.setLayouts({{from, layout::removeNode(*store.layout(from), {1})},
                          {to, splitOf({panelCell("c"), panelCell("b")})}});
        store.undo(to);
        QCOMPARE(panelIds(*store.layout(from)), (QStringList{"a", "b"}));
        QCOMPARE(panelIds(*store.layout(to)), QStringList{"c"});
        store.redo(from);
        QCOMPARE(panelIds(*store.layout(from)), QStringList{"a"});
        QCOMPARE(panelIds(*store.layout(to)), (QStringList{"c", "b"}));
    }

    void saysWhenItCannotSave()
    {
        // A file where the folder should be.
        write(temporary->filePath("ui"), "in the way");
        DashboardStore store(folder, sessionDashboardRules(), ensurePrivateFolder);
        QSignalSpy spy(&store, &DashboardStore::failed);
        store.add(dashboard("One"));
        QVERIFY(!store.flush());
        QCOMPARE(spy.count(), 1);
        // And saves once it can.
        QVERIFY(QFile::remove(temporary->filePath("ui")));
        QVERIFY(store.flush());
    }

    void uiState()
    {
        const QString file = temporary->filePath("ui/state.json");
        UiState state(file);
        QVERIFY(!state.load());
        state.open = {"a", "b"};
        state.detached = {"c"};
        state.current = "b";
        state.foldsBranches = true;
        state.foldsSummaries = true;
        QVERIFY(state.showsHiddenTitleBars);
        state.hidesTitleBars = true;
        state.showsHiddenTitleBars = false;
        state.setPlace("main", "desk", {QRect(10, 20, 300, 200), true});
        QVERIFY(state.save());

        UiState again(file);
        QVERIFY(again.load());
        QCOMPARE(again.open, state.open);
        QCOMPARE(again.detached, state.detached);
        QCOMPARE(again.current, state.current);
        QVERIFY(again.foldsBranches);
        QVERIFY(again.foldsSummaries);
        QVERIFY(again.hidesTitleBars);
        QVERIFY(!again.showsHiddenTitleBars);
        QVERIFY(again.place("main", "desk")->maximized);
        // A setup never seen starts from the last one.
        QCOMPARE(again.place("main", "train")->geometry, QRect(10, 20, 300, 200));
        again.setPlace("main", "train", {QRect(0, 0, 100, 100), false});
        QCOMPARE(again.place("main", "train")->geometry, QRect(0, 0, 100, 100));
        QCOMPARE(again.place("main", "desk")->geometry, QRect(10, 20, 300, 200));
        QVERIFY(!again.place("other", "desk"));
        again.forget("main");
        QVERIFY(!again.place("main", "desk"));
    }

private:
    std::unique_ptr<QTemporaryDir> temporary;
    QString folder;
};

QTEST_GUILESS_MAIN(DashboardStoreTest)
#include "tst_dashboardstore.moc"
