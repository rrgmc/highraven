// Copied from src/core/LayoutTree.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted: a cell holds a panel instead of a reference to an item.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include <QJsonObject>
#include <QMetaType>
#include <QString>
#include <Qt>

#include <functional>
#include <optional>
#include <vector>

namespace highraven
{

// The panel of a cell, as it is saved. It belongs to its cell: a copy is another panel with an ID
// of its own, and removing the cell removes it.
struct Panel {
    QString id;           // unique in its dashboard, and never changed
    QString type;         // of a PanelType; a type this version does not know is kept as it is
    QString title;        // the user's own, or empty
    QJsonObject settings; // only the panel's type understands them
    QString color{};      // "#4a7bd0" for the border and the header, or empty for the usual ones
    bool hidesHeader = false; // its title bar shows only when it is asked for
    QString background{};     // "#d0e2f7", framecolor::kOfWindow, or empty for the usual one

    // Keys this version does not know, written back unchanged.
    QJsonObject extra{};

    friend bool operator==(const Panel &a, const Panel &b) = default;
};

// One node of a layout tree: a split, a tab group or a cell.
// The tree is a value. Edits copy it, change the copy and return it.
struct LayoutNode {
    enum class Kind { Split, Tabs, Cell };
    Kind kind = Kind::Cell;

    // Split
    Qt::Orientation dir = Qt::Horizontal; // Horizontal is "h", side by side
    std::vector<double> sizes;            // ratios, one per child

    // Split and Tabs
    std::vector<LayoutNode> children;

    // Tabs
    std::vector<QString> titles; // one per child
    // One per child: whether the tab shows how many sessions the list in it has.
    std::vector<bool> counted;
    int current = 0;
    bool collapseSingle = false;

    // Cell
    std::optional<Panel> panel; // nullopt is an empty cell

    // Keys this version does not know, written back unchanged.
    QJsonObject extra;
};

// A node's position: the child indices from the root. The root is {}.
using NodePath = std::vector<int>;

enum class Edge { Left, Right, Top, Bottom };

// Where a dragged node or a new panel lands on a target node.
struct DropZone {
    // Replace puts the dropped content in the target cell instead of what the cell held. A drag
    // with Ctrl held gives it.
    enum class Kind { Edge, Center, TabBar, Replace };
    Kind kind = Kind::Center;
    Edge edge = Edge::Right; // for Kind::Edge
    int tabIndex = 0;        // for Kind::TabBar: the insert position
};

// The result of an edit: the new tree, and the path of the node the edit made or moved, in the new
// tree before normalization.
struct EditResult {
    LayoutNode tree;
    NodePath path;
};

// JSON conversion (docs/design.md, "Storage"). Implemented in LayoutTreeJson.cpp.
Panel panelFromJson(const QJsonObject &json);
QJsonObject panelToJson(const Panel &panel);
LayoutNode layoutFromJson(const QJsonObject &json);
QJsonObject layoutToJson(const LayoutNode &node);

namespace layout
{

// Tree access and edits. Implemented in LayoutTree.cpp.
// Paths given to an edit must be valid for the tree. An edit never normalizes.

LayoutNode emptyLayout(); // one empty cell
const LayoutNode *nodeAt(const LayoutNode &tree, const NodePath &path);
std::vector<NodePath> cellPaths(const LayoutNode &tree); // in depth-first order
// Calls visit for every panel of the tree, in depth-first order.
void forEachPanel(LayoutNode &tree, const std::function<void(Panel &)> &visit);
void forEachPanel(const LayoutNode &tree, const std::function<void(const Panel &)> &visit);
// The panel with that ID, or null.
const Panel *findPanel(const LayoutNode &tree, const QString &id);

// Splits the node at path, putting a new cell with panel on the given edge.
EditResult splitCell(const LayoutNode &tree, const NodePath &path, Edge edge,
                     const std::optional<Panel> &panel);
// Wraps the node at path in a tab group with one tab.
EditResult wrapInTabs(const LayoutNode &tree, const NodePath &path, const QString &title);
// Adds a tab with panel to the tab group holding the node at path, or wraps the node in a tab group
// first if it is not in one. Returns the new tab's path.
EditResult addTab(const LayoutNode &tree, const NodePath &path, const std::optional<Panel> &panel,
                  const QString &title);
EditResult insertTab(const LayoutNode &tree, const NodePath &tabsPath, int index,
                     const std::optional<Panel> &panel, const QString &title);
LayoutNode setPanel(const LayoutNode &tree, const NodePath &path,
                    const std::optional<Panel> &panel);
LayoutNode removeNode(const LayoutNode &tree, const NodePath &path);
// Moves the node at from to the zone of the node at to. Returns the moved node's path.
EditResult moveNode(const LayoutNode &tree, const NodePath &from, const NodePath &to,
                    const DropZone &zone);
LayoutNode renameTab(const LayoutNode &tree, const NodePath &tabsPath, int index,
                     const QString &title);
LayoutNode setTabCounted(const LayoutNode &tree, const NodePath &tabsPath, int index,
                         bool isCounted);
// False also for a tab that is not there.
bool isTabCounted(const LayoutNode &tabs, int index);
LayoutNode moveTab(const LayoutNode &tree, const NodePath &tabsPath, int from, int to);
LayoutNode setCurrentTab(const LayoutNode &tree, const NodePath &tabsPath, int index);
LayoutNode setCollapseSingle(const LayoutNode &tree, const NodePath &tabsPath, bool collapse);
LayoutNode setSizes(const LayoutNode &tree, const NodePath &splitPath,
                    const std::vector<double> &sizes);

// True if both trees have the same nodes and the same panels, by their IDs. It ignores sizes,
// current tabs, which tabs show a count, and the titles and settings of panels: none of them needs
// the widgets rebuilt, and a change of a filter must not rebuild its panel.
bool sameShape(const LayoutNode &a, const LayoutNode &b);

// True if both trees also have the same sizes, and show a count on the same tabs: what is left is
// not a layout edit.
bool sameLayout(const LayoutNode &a, const LayoutNode &b);

// Applies the normalization rules of LayoutNormalize.cpp until nothing changes. If track is given,
// it is set to the tracked node's new path in the result, or to nullopt if the node is gone. A path
// that does not lead to a node of the input sets nullopt too.
LayoutNode normalize(const LayoutNode &tree, std::optional<NodePath> *track = nullptr);

} // namespace layout

} // namespace highraven

Q_DECLARE_METATYPE(highraven::LayoutNode)
