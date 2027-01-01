// Copied from tests/core/tst_layout_json.cpp of mirante-core
// (https://github.com/rrgmc/mirante-core), and adapted. Copyright (c) 2026 Rangel Reale, MIT
// license: licenses/mirante-core.txt JSON conversion of layout trees and panels.
#include "dashboard/layout/LayoutTree.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QTest>

using namespace highraven;

namespace
{

QJsonObject parse(const char *text)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(QByteArray(text), &error);
    if (error.error != QJsonParseError::NoError)
        qFatal("bad test JSON: %s", qPrintable(error.errorString()));
    return document.object();
}

const char *const DocExample = R"({
  "type": "split", "dir": "h", "sizes": [2, 1],
  "children": [
    { "type": "cell", "panel": { "id": "claude-1", "type": "test", "settings": {} } },
    { "type": "tabs", "current": 0,
      "tabs": [
        { "title": "Issues", "node": {
            "type": "split", "dir": "v", "sizes": [1, 1],
            "children": [
              { "type": "cell", "panel": { "id": "jira-1", "type": "test", "settings": {} } },
              { "type": "cell", "panel": { "id": "jira-2", "type": "test", "settings": {} } }
            ] } },
        { "title": "MR", "node": { "type": "cell", "panel": { "id": "mr-1", "type": "test", "settings": {} } } }
      ] }
  ]
})";

} // namespace

class TestLayoutJson : public QObject
{
    Q_OBJECT

private slots:
    void panelKeys()
    {
        const QJsonObject json = parse(
            R"({ "id": "p1", "type": "sessions", "title": "Mine", "settings": { "a": [1] } })");
        const Panel panel = panelFromJson(json);
        QCOMPARE(panel.id, QStringLiteral("p1"));
        QCOMPARE(panel.type, QStringLiteral("sessions"));
        QCOMPARE(panel.title, QStringLiteral("Mine"));
        QCOMPARE(panel.settings, parse(R"({ "a": [1] })"));
        QCOMPARE(panelToJson(panel), json);

        // No title of its own is not written. Values of the wrong kind are not set.
        QCOMPARE(panelToJson(panelFromJson(parse(R"({ "id": 4, "type": "x", "title": null })"))),
                 parse(R"({ "id": "", "type": "x", "settings": {} })"));

        // A color is kept in lower case; one that does not parse is none, and is not written.
        const QJsonObject plain{{"id", "c"}, {"type", "x"}, {"settings", QJsonObject()}};
        QJsonObject withColor = plain;
        withColor.insert("colour", QStringLiteral("#3B82F6"));
        const Panel colored = panelFromJson(withColor);
        QCOMPARE(colored.color, QStringLiteral("#3b82f6"));
        withColor.insert("colour", colored.color);
        QCOMPARE(panelToJson(colored), withColor);
        withColor.insert("colour", QStringLiteral("blurple"));
        QCOMPARE(panelToJson(panelFromJson(withColor)), plain);

        // Whether the title bar is hidden is written only when it is.
        QVERIFY(!panelFromJson(plain).hidesHeader);
        QJsonObject hidden = plain;
        hidden.insert("hidesHeader", true);
        QVERIFY(panelFromJson(hidden).hidesHeader);
        QCOMPARE(panelToJson(panelFromJson(hidden)), hidden);
        hidden.insert("hidesHeader", false);
        QCOMPARE(panelToJson(panelFromJson(hidden)), plain);

        // A background is a color or the window's; anything else is none.
        QJsonObject onColor = plain;
        for (const char *background : {"#d0e2f7", "window"}) {
            onColor.insert("background", QLatin1String(background));
            QCOMPARE(panelFromJson(onColor).background, QLatin1String(background));
            QCOMPARE(panelToJson(panelFromJson(onColor)), onColor);
        }
        onColor.insert("background", "blurple");
        QCOMPARE(panelToJson(panelFromJson(onColor)), plain);

        // A later version's keys are written back.
        const QJsonObject later =
            parse(R"({ "id": "p", "type": "x", "settings": {}, "pinned": true })");
        QCOMPARE(panelToJson(panelFromJson(later)), later);
    }

    void docExample()
    {
        const QJsonObject json = parse(DocExample);
        const LayoutNode tree = layoutFromJson(json);
        QCOMPARE(tree.kind, LayoutNode::Kind::Split);
        QCOMPARE(tree.dir, Qt::Horizontal);
        QCOMPARE(tree.sizes, (std::vector<double>{2, 1}));
        QCOMPARE(tree.children.size(), std::size_t(2));
        QCOMPARE(tree.children[0].panel->id, QStringLiteral("claude-1"));

        const LayoutNode &tabs = tree.children[1];
        QCOMPARE(tabs.kind, LayoutNode::Kind::Tabs);
        QCOMPARE(tabs.titles,
                 (std::vector<QString>{QStringLiteral("Issues"), QStringLiteral("MR")}));
        QCOMPARE(tabs.current, 0);
        QVERIFY(!tabs.collapseSingle);
        QCOMPARE(tabs.children[0].kind, LayoutNode::Kind::Split);
        QCOMPARE(tabs.children[0].dir, Qt::Vertical);
        QCOMPARE(tabs.children[0].children[1].panel->id, QStringLiteral("jira-2"));
        QCOMPARE(tabs.children[1].panel->id, QStringLiteral("mr-1"));
        QVERIFY(tree.extra.isEmpty());
        QVERIFY(tabs.extra.isEmpty());

        QCOMPARE(layoutToJson(tree), json);
    }

    void emptyCell()
    {
        const LayoutNode cell = layoutFromJson(parse(R"({ "type": "cell", "panel": null })"));
        QCOMPARE(cell.kind, LayoutNode::Kind::Cell);
        QVERIFY(!cell.panel);
        QCOMPARE(layoutToJson(cell), parse(R"({ "type": "cell", "panel": null })"));
        QCOMPARE(layoutToJson(LayoutNode{}), parse(R"({ "type": "cell", "panel": null })"));

        // A missing, empty or unusable panel is an empty cell too.
        QVERIFY(!layoutFromJson(parse(R"({ "type": "cell" })")).panel);
        QVERIFY(!layoutFromJson(parse(R"({ "type": "cell", "panel": {} })")).panel);
        QVERIFY(!layoutFromJson(parse(R"({ "type": "cell", "panel": { "id": "p" } })")).panel);
        QVERIFY(!layoutFromJson(parse(R"({ "type": "cell", "panel": "i-1" })")).panel);
    }

    // A file from somebody else must not make more widgets than the program can hold.
    void tooDeepOrTooMany()
    {
        const auto deep = [](int levels) {
            QJsonObject json = parse(R"({ "type": "cell", "panel": null })");
            for (int i = 0; i < levels; ++i)
                json = {{"type", "tabs"},
                        {"current", 0},
                        {"tabs", QJsonArray{QJsonObject{{"title", ""}, {"node", json}}}}};
            return json;
        };
        const auto depth = [](const LayoutNode &tree) {
            int levels = 0;
            for (const LayoutNode *node = &tree; !node->children.empty(); ++levels)
                node = &node->children.front();
            return levels;
        };
        QCOMPARE(depth(layoutFromJson(deep(30))), 30);
        const LayoutNode cut = layoutFromJson(deep(300));
        QCOMPARE(depth(cut), 50);
        QCOMPARE(layoutToJson(cut), deep(300)); // nothing of it is lost

        const auto wide = [](int cells) {
            QJsonArray children;
            QJsonArray sizes;
            for (int i = 0; i < cells; ++i) {
                children.append(parse(R"({ "type": "cell", "panel": null })"));
                sizes.append(1);
            }
            return QJsonObject{
                {"type", "split"}, {"dir", "h"}, {"sizes", sizes}, {"children", children}};
        };
        QCOMPARE(layoutFromJson(wide(500)).children.size(), std::size_t(500));
        const LayoutNode many = layoutFromJson(wide(5000));
        QVERIFY(many.children.empty());
        QCOMPARE(layoutToJson(many), wide(5000));
        // Also when no single node has too many.
        const QJsonObject half = wide(1200);
        const LayoutNode both =
            layoutFromJson({{"type", "split"}, {"dir", "v"}, {"children", QJsonArray{half, half}}});
        QCOMPARE(both.children.at(0).children.size(), std::size_t(1200));
        QVERIFY(both.children.at(1).children.empty());
    }

    void unknownKeysKept()
    {
        const QJsonObject json = parse(R"({ "type": "split", "dir": "v", "sizes": [1, 2],
            "locked": true, "children": [
                { "type": "cell", "panel": { "id": "a", "type": "test", "settings": {} }, "zoom": 1.5 },
                { "type": "tabs", "current": 0, "collapseSingle": true, "style": "pills",
                  "tabs": [ { "title": "x", "node": { "type": "cell", "panel": null } } ] } ] })");
        const LayoutNode tree = layoutFromJson(json);
        QCOMPARE(tree.extra, parse(R"({ "locked": true })"));
        QCOMPARE(tree.children[0].extra, parse(R"({ "zoom": 1.5 })"));
        QCOMPARE(tree.children[1].extra, parse(R"({ "style": "pills" })"));
        QCOMPARE(layoutToJson(tree), json);
    }

    void unknownNodeType()
    {
        // An unknown node is an empty cell that is written back unchanged.
        const QJsonObject json = parse(R"({ "type": "split", "dir": "h", "sizes": [1, 1],
            "children": [ { "type": "cell", "panel": null },
                          { "type": "grid", "rows": [ { "type": "cell" } ] } ] })");
        const LayoutNode tree = layoutFromJson(json);
        const LayoutNode &grid = tree.children[1];
        QCOMPARE(grid.kind, LayoutNode::Kind::Cell);
        QVERIFY(!grid.panel);
        QCOMPARE(layoutToJson(tree), json);

        // Once an edit gives it a panel, it is a plain cell.
        LayoutNode edited = grid;
        edited.panel = Panel{QStringLiteral("i-1"), QStringLiteral("test"), QString(), {}, {}};
        QCOMPARE(
            layoutToJson(edited),
            parse(
                R"({ "type": "cell", "panel": { "id": "i-1", "type": "test", "settings": {} } })"));

        // A node without a type is an empty cell that keeps its other keys.
        const LayoutNode untyped = layoutFromJson(parse(R"({ "dir": "h" })"));
        QCOMPARE(untyped.kind, LayoutNode::Kind::Cell);
        QVERIFY(!untyped.panel);
        QCOMPARE(layoutToJson(untyped), parse(R"({ "type": "cell", "panel": null, "dir": "h" })"));
    }

    void splitRepairs()
    {
        // Sizes that do not fit the children become equal.
        const LayoutNode wrongCount = layoutFromJson(parse(R"({ "type": "split", "dir": "h",
            "sizes": [1], "children": [ { "type": "cell" }, { "type": "cell" } ] })"));
        QCOMPARE(wrongCount.sizes, (std::vector<double>{1, 1}));

        const LayoutNode badValue = layoutFromJson(parse(R"({ "type": "split", "dir": "h",
            "sizes": [1, -2, "x"], "children": [ {"type": "cell"}, {"type": "cell"}, {"type": "cell"} ] })"));
        QCOMPARE(badValue.sizes, (std::vector<double>{1, 1, 1}));
        QVERIFY(badValue.extra.isEmpty());

        // A missing dir is "h", and children that are not objects are empty cells.
        const LayoutNode noDir = layoutFromJson(parse(R"({ "type": "split",
            "children": [ 5, { "type": "cell", "panel": { "id": "a", "type": "test", "settings": {} } } ] })"));
        QCOMPARE(noDir.dir, Qt::Horizontal);
        QCOMPARE(noDir.children.size(), std::size_t(2));
        QCOMPARE(noDir.children[0].kind, LayoutNode::Kind::Cell);
        QVERIFY(!noDir.children[0].panel);
        QCOMPARE(layoutToJson(noDir), parse(R"({ "type": "split", "dir": "h", "sizes": [1, 1],
            "children": [ { "type": "cell", "panel": null }, { "type": "cell", "panel": { "id": "a", "type": "test", "settings": {} } } ] })"));

        // A split without children stays empty, for normalization to handle.
        const LayoutNode empty = layoutFromJson(parse(R"({ "type": "split", "dir": "v" })"));
        QCOMPARE(empty.kind, LayoutNode::Kind::Split);
        QVERIFY(empty.children.empty());
        QVERIFY(empty.sizes.empty());
    }

    void tabsRepairs()
    {
        // current out of range is 0. A tab without a node is an empty cell.
        const LayoutNode tabs = layoutFromJson(parse(R"({ "type": "tabs", "current": 3,
            "tabs": [ { "title": "a" }, { "node": { "type": "cell", "panel": { "id": "x", "type": "test", "settings": {} } } }, 7 ] })"));
        QCOMPARE(tabs.kind, LayoutNode::Kind::Tabs);
        QCOMPARE(tabs.current, 0);
        QVERIFY(!tabs.collapseSingle);
        QCOMPARE(tabs.children.size(), std::size_t(3));
        QCOMPARE(tabs.titles, (std::vector<QString>{QStringLiteral("a"), QString(), QString()}));
        QVERIFY(!tabs.children[0].panel);
        QCOMPARE(tabs.children[1].panel->id, QStringLiteral("x"));

        QCOMPARE(
            layoutFromJson(parse(R"({ "type": "tabs", "current": -1, "tabs": [ {} ] })")).current,
            0);
        QCOMPARE(layoutFromJson(parse(R"({ "type": "tabs", "current": 0.5, "tabs": [ {}, {} ] })"))
                     .current,
                 0);
        QCOMPARE(layoutFromJson(parse(R"({ "type": "tabs", "current": 1, "tabs": [ {}, {} ] })"))
                     .current,
                 1);
    }

    void tabCounts()
    {
        const QJsonObject json = parse(R"({ "type": "tabs", "current": 0, "tabs": [
            { "title": "a", "count": true, "node": { "type": "cell", "panel": null } },
            { "title": "b", "node": { "type": "cell", "panel": null } } ] })");
        const LayoutNode tabs = layoutFromJson(json);
        QCOMPARE(tabs.counted, (std::vector<bool>{true, false}));
        QCOMPARE(layoutToJson(tabs), json);
    }

    void writesMissingSizesAndTitles()
    {
        // A tree built in code with too few sizes or titles is still written whole.
        LayoutNode split;
        split.kind = LayoutNode::Kind::Split;
        split.dir = Qt::Vertical;
        split.children.resize(2);
        QCOMPARE(layoutToJson(split), parse(R"({ "type": "split", "dir": "v", "sizes": [1, 1],
            "children": [ { "type": "cell", "panel": null }, { "type": "cell", "panel": null } ] })"));

        LayoutNode tabs;
        tabs.kind = LayoutNode::Kind::Tabs;
        tabs.children.resize(1);
        tabs.collapseSingle = true;
        QCOMPARE(layoutToJson(tabs),
                 parse(R"({ "type": "tabs", "current": 0, "collapseSingle": true,
            "tabs": [ { "title": "", "node": { "type": "cell", "panel": null } } ] })"));
    }
};

QTEST_GUILESS_MAIN(TestLayoutJson)
#include "tst_layoutjson.moc"
