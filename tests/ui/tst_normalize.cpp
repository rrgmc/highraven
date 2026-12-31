// Copied from tests/core/tst_normalise.cpp of mirante-core (https://github.com/rrgmc/mirante-core),
// and adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt Tests
// layout::normalize(): each rule, combinations, size scaling, validity fixes, idempotence and path
// tracking.
#include "dashboard/layout/LayoutTree.h"

#include <QTest>

#include <cmath>
#include <cstddef>
#include <utility>

using namespace highraven;

namespace
{

LayoutNode cell(const QString &item)
{
    LayoutNode node;
    node.panel = Panel{item, QStringLiteral("test"), QString(), {}, {}};
    return node;
}

LayoutNode empty()
{
    return LayoutNode();
}

LayoutNode split(Qt::Orientation dir, std::vector<LayoutNode> children,
                 std::vector<double> sizes = {})
{
    LayoutNode node;
    node.kind = LayoutNode::Kind::Split;
    node.dir = dir;
    if (sizes.empty())
        sizes.assign(children.size(), 1.0);
    node.sizes = std::move(sizes);
    node.children = std::move(children);
    return node;
}

LayoutNode hsplit(std::vector<LayoutNode> children, std::vector<double> sizes = {})
{
    return split(Qt::Horizontal, std::move(children), std::move(sizes));
}

LayoutNode vsplit(std::vector<LayoutNode> children, std::vector<double> sizes = {})
{
    return split(Qt::Vertical, std::move(children), std::move(sizes));
}

LayoutNode tabs(std::vector<LayoutNode> children, bool collapseSingle = false, int current = 0)
{
    LayoutNode node;
    node.kind = LayoutNode::Kind::Tabs;
    for (std::size_t i = 0; i < children.size(); ++i)
        node.titles.push_back(QStringLiteral("t%1").arg(i));
    node.children = std::move(children);
    node.collapseSingle = collapseSingle;
    node.current = current;
    return node;
}

// A text form of a tree, with structure, sizes, titles and current tab.
// h[1:a,2:-] is a horizontal split of cell a and an empty cell.
QString describe(const LayoutNode &node)
{
    QString text;
    if (node.kind == LayoutNode::Kind::Cell) {
        if (node.panel)
            return node.panel->id;
        return QStringLiteral("-");
    }
    if (node.kind == LayoutNode::Kind::Split) {
        text = node.dir == Qt::Horizontal ? QStringLiteral("h[") : QStringLiteral("v[");
        for (std::size_t i = 0; i < node.children.size(); ++i) {
            if (i > 0)
                text += QLatin1Char(',');
            const QString size = i < node.sizes.size() ? QString::number(node.sizes[i], 'g', 6)
                                                       : QStringLiteral("?");
            text += size + QLatin1Char(':') + describe(node.children[i]);
        }
        return text + QLatin1Char(']');
    }
    text = QStringLiteral("tabs%1%2[").arg(node.current).arg(node.collapseSingle ? "c" : "");
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        if (i > 0)
            text += QLatin1Char(',');
        const QString title = i < node.titles.size() ? node.titles[i] : QStringLiteral("?");
        text += title + QLatin1Char('=') + describe(node.children[i]);
    }
    if (node.titles.size() > node.children.size())
        text += QStringLiteral("+titles");
    return text + QLatin1Char(']');
}

QString normalized(const LayoutNode &tree)
{
    return describe(layout::normalize(tree));
}

// The node at path. path must be valid.
const LayoutNode &at(const LayoutNode &tree, const NodePath &path)
{
    const LayoutNode *node = &tree;
    for (int index : path)
        node = &node->children[static_cast<std::size_t>(index)];
    return *node;
}

} // namespace

class TestNormalize : public QObject
{
    Q_OBJECT

private slots:
    void normalizes_data()
    {
        QTest::addColumn<LayoutNode>("tree");
        QTest::addColumn<QString>("expected");
        const auto stays = [](const char *name, const LayoutNode &tree) {
            QTest::newRow(name) << tree << describe(tree);
        };
        const auto becomes = [](const char *name, const LayoutNode &tree, const char *expected) {
            QTest::newRow(name) << tree << QString::fromLatin1(expected);
        };
        const LayoutNode a = cell("a");
        const LayoutNode b = cell("b");
        const LayoutNode c = cell("c");
        const LayoutNode d = cell("d");

        stays("a valid tree", hsplit({a, vsplit({b, tabs({c, empty()})})}, {1, 2}));

        // Rule 1.
        becomes("a split with one child", hsplit({a}), "a");
        becomes("a split with one child in another", hsplit({a, vsplit({b})}), "h[1:a,1:b]");

        // Rule 2.
        becomes("a split in one of its direction: 1:3 of a half",
                hsplit({a, hsplit({b, c}, {1, 3})}, {1, 1}), "h[1:a,0.25:b,0.75:c]");
        becomes("a split in one of its direction: 2:2 of three quarters",
                vsplit({vsplit({a, b}, {2, 2}), c}, {3, 1}), "v[1.5:a,1.5:b,1:c]");
        becomes("splits of one direction in each other", hsplit({hsplit({hsplit({a, b}), c}), d}),
                "h[0.25:a,0.25:b,0.5:c,1:d]");
        becomes("splits of one direction with fractions",
                hsplit({hsplit({a, b}, {1, 2}), hsplit({c, d}, {3, 7})}, {0.3, 0.7}),
                "h[0.1:a,0.2:b,0.21:c,0.49:d]");
        stays("a split in one of the other direction", hsplit({a, vsplit({b, c})}));

        // Rule 3.
        becomes("tabs without a child", tabs({}), "-");
        becomes("tabs without a child in a split", hsplit({a, tabs({})}), "h[1:a,1:-]");

        // Rule 4.
        stays("a single tab", tabs({a}));
        becomes("a single tab that collapses", tabs({a}, true), "a");
        stays("two tabs that would collapse", tabs({a, b}, true));

        // Rule 5: the inner group replaces the outer one, at any depth of nesting.
        becomes("a single tab around tabs", tabs({tabs({a, b})}), "tabs0[t0=a,t1=b]");
        becomes("single tabs in each other", tabs({tabs({tabs({a})})}), "tabs0[t0=a]");
        becomes("a single tab around tabs in a split", hsplit({cell("x"), tabs({tabs({a})})}),
                "h[1:x,1:tabs0[t0=a]]");
        // They add a level that the user can see.
        stays("tabs in one of several tabs", tabs({tabs({a, b}), c}));

        stays("empty cells in a split", hsplit({empty(), empty()}));
        stays("an empty cell in a tab", tabs({empty()}));
        stays("an empty cell", empty());
        becomes("a split without a child", hsplit({}), "-");
        becomes("a split without a child in another", vsplit({a, hsplit({})}), "v[1:a,1:-]");

        becomes("too few sizes", hsplit({a, b}, {1}), "h[1:a,1:b]");
        becomes("too many sizes", hsplit({a, b}, {1, 2, 3}), "h[1:a,1:b]");
        becomes("a size of 0", hsplit({a, b}, {2, 0}), "h[1:a,1:b]");
        becomes("a size below 0", hsplit({a, b}, {-1, 2}), "h[1:a,1:b]");
        becomes("a size that is no number", hsplit({a, b}, {std::nan(""), 2}), "h[1:a,1:b]");
        stays("sizes below 1", hsplit({a, b}, {0.3, 0.7}));
        becomes("bad sizes of an absorbed split", hsplit({a, hsplit({b, c}, {0, 5})}, {1, 1}),
                "h[1:a,0.5:b,0.5:c]");

        becomes("a current tab below 0", tabs({a, b}, false, -1), "tabs0[t0=a,t1=b]");
        becomes("a current tab after the last", tabs({a, b}, false, 5), "tabs1[t0=a,t1=b]");
        stays("the last tab is current", tabs({a, b}, false, 1));
        LayoutNode few = tabs({a, b, c});
        few.titles = {QStringLiteral("x")};
        becomes("too few titles", few, "tabs0[x=a,=b,=c]");
        LayoutNode many = tabs({a});
        many.titles = {QStringLiteral("x"), QStringLiteral("y")};
        becomes("too many titles", many, "tabs0[x=a]");

        becomes("rule 4, then rule 2", hsplit({a, tabs({hsplit({b, c})}, true)}),
                "h[1:a,0.5:b,0.5:c]");
        becomes("rule 1, then rule 2", vsplit({cell("x"), hsplit({vsplit({a, b})})}),
                "v[1:x,0.5:a,0.5:b]");
        becomes("rules 3 and 1", hsplit({a, vsplit({tabs({})})}), "h[1:a,1:-]");
        becomes("all of it collapses to a cell", hsplit({vsplit({tabs({hsplit({a})}, true)})}),
                "a");
        becomes("rules 4, 1 and 2 in each other",
                vsplit({hsplit({vsplit({tabs({vsplit({a, b})}, true)})}), c}),
                "v[0.5:a,0.5:b,1:c]");
        becomes("several faults", hsplit({tabs({a, b}, false, 9), hsplit({}), c}, {0}),
                "h[1:tabs1[t0=a,t1=b],1:-,1:c]");
    }

    void normalizes()
    {
        QFETCH(LayoutNode, tree);
        QFETCH(QString, expected);
        const LayoutNode once = layout::normalize(tree);
        QCOMPARE(describe(once), expected);
        QCOMPARE(describe(layout::normalize(once)), expected);
    }

    void rule1KeepsChildExtra()
    {
        LayoutNode child = cell("a");
        child.extra.insert(QStringLiteral("child"), 1);
        LayoutNode wrapper = hsplit({child});
        wrapper.extra.insert(QStringLiteral("wrapper"), 2);
        const LayoutNode result = layout::normalize(wrapper);
        QCOMPARE(result.extra.value(QStringLiteral("child")).toInt(), 1);
        QVERIFY(!result.extra.contains(QStringLiteral("wrapper")));
    }

    void tracks_data()
    {
        QTest::addColumn<LayoutNode>("tree");
        QTest::addColumn<std::optional<NodePath>>("from");
        QTest::addColumn<std::optional<NodePath>>("to"); // none for what is gone
        const auto row =
            [](const char *name, const LayoutNode &tree, const std::optional<NodePath> &from,
               const std::optional<NodePath> &to) { QTest::newRow(name) << tree << from << to; };
        const LayoutNode a = cell("a");
        const LayoutNode b = cell("b");
        const LayoutNode c = cell("c");
        const LayoutNode d = cell("d");
        const std::optional<NodePath> gone;

        row("nothing changes", hsplit({a, vsplit({b, c})}), NodePath{1, 0}, NodePath{1, 0});
        row("nothing is tracked", hsplit({a}), std::nullopt, std::nullopt);
        row("no such child", hsplit({a, b}), NodePath{5}, gone);
        row("a child of a cell", hsplit({a, b}), NodePath{0, 0}, gone);

        // h[a, h[b, v[c, d]], e]: the inner h is absorbed.
        const LayoutNode merged = hsplit({a, hsplit({b, vsplit({c, d})}), cell("e")});
        row("in an absorbed split", merged, NodePath{1, 1, 1}, NodePath{2, 1});
        row("after an absorbed split", merged, NodePath{2}, NodePath{3});
        row("before an absorbed split", merged, NodePath{0}, NodePath{0});
        row("an absorbed split", merged, NodePath{1}, gone);

        row("a split with one child", vsplit({a, hsplit({b})}), NodePath{1}, gone);
        row("the child of a split with one", vsplit({a, hsplit({b})}), NodePath{1, 0}, NodePath{1});
        row("a single tab that collapses", vsplit({a, tabs({b}, true)}), NodePath{1}, gone);
        row("in a single tab that collapses", vsplit({a, tabs({hsplit({b, c})}, true)}),
            NodePath{1, 0, 1}, NodePath{1, 1});
        // The v goes (rule 1), then its h is absorbed (rule 2).
        const LayoutNode both = hsplit({a, vsplit({hsplit({b, c})})});
        row("in the only child, which is absorbed", both, NodePath{1, 0, 1}, NodePath{2});
        row("the only child, which is absorbed", both, NodePath{1, 0}, gone);

        // The root h is replaced by its only child v.
        const LayoutNode replaced = hsplit({vsplit({a, b})});
        row("a root that is replaced", replaced, NodePath{}, gone);
        row("what replaces the root", replaced, NodePath{0}, NodePath{});
        row("in what replaces the root", replaced, NodePath{0, 1}, NodePath{1});
        row("a root that stays", hsplit({a, b}), NodePath{}, NodePath{});
        row("tabs that become an empty cell", hsplit({a, tabs({})}), NodePath{1}, NodePath{1});
    }

    void tracks()
    {
        QFETCH(LayoutNode, tree);
        QFETCH(std::optional<NodePath>, from);
        QFETCH(std::optional<NodePath>, to);
        std::optional<NodePath> track = from;
        const LayoutNode result = layout::normalize(tree, &track);
        QCOMPARE(track, to);
        if (to)
            QCOMPARE(describe(at(result, *to)), normalized(at(tree, *from)));
    }
};

QTEST_GUILESS_MAIN(TestNormalize)
#include "tst_normalize.moc"
