// Copied from src/layout/Presets.cpp of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#include "dashboard/layout/Presets.h"

#include <QCoreApplication>

#include <utility>

namespace highraven::presets
{

namespace
{

using Kind = LayoutNode::Kind;
using TabTitle = std::function<QString(const Panel &)>;

enum Preset { Full, SideBySide, Stacked, Grid, LargeTop, LargeLeft, Tabs, PresetCount };

// Hands out the panels in order, then empty cells.
class Filler
{
public:
    Filler(const LayoutNode &current, const TabTitle &tabTitle) : m_tabTitle(tabTitle)
    {
        layout::forEachPanel(current, [this](const Panel &panel) { m_panels.push_back(panel); });
    }

    LayoutNode cell()
    {
        LayoutNode node;
        if (m_next < m_panels.size())
            node.panel = m_panels[m_next++];
        return node;
    }

    // The last cell of a layout: it also takes every panel that is left, as tabs.
    LayoutNode lastCell() { return m_next + 1 < m_panels.size() ? tabs() : cell(); }

    // One tab for each panel that is left, or one empty tab.
    LayoutNode tabs()
    {
        LayoutNode node;
        node.kind = Kind::Tabs;
        do {
            node.children.push_back(cell());
            const std::optional<Panel> &panel = node.children.back().panel;
            node.titles.push_back(panel && m_tabTitle ? m_tabTitle(*panel) : QString());
        } while (m_next < m_panels.size());
        return node;
    }

private:
    const TabTitle &m_tabTitle;
    std::vector<Panel> m_panels;
    std::size_t m_next = 0;
};

LayoutNode split(Qt::Orientation dir, std::vector<double> sizes, std::vector<LayoutNode> children)
{
    LayoutNode node;
    node.kind = Kind::Split;
    node.dir = dir;
    node.sizes = std::move(sizes);
    node.children = std::move(children);
    return node;
}

} // namespace

QStringList names()
{
    return {
        QCoreApplication::translate("Presets", "Full"),
        QCoreApplication::translate("Presets", "Two side by side"),
        QCoreApplication::translate("Presets", "Two stacked"),
        QCoreApplication::translate("Presets", "Grid of four"),
        QCoreApplication::translate("Presets", "One large on top, two below"),
        QCoreApplication::translate("Presets", "One large on the left, two stacked on the right"),
        QCoreApplication::translate("Presets", "Tabs"),
    };
}

LayoutNode build(int index, const LayoutNode &current, const TabTitle &tabTitle)
{
    Filler f(current, tabTitle);
    // Each child is made in its own statement, so the cells are filled in depth-first order
    // whatever order the compiler evaluates arguments in.
    switch (index) {
    case SideBySide:
    case Stacked: {
        LayoutNode first = f.cell();
        LayoutNode second = f.lastCell();
        return split(index == SideBySide ? Qt::Horizontal : Qt::Vertical, {1.0, 1.0},
                     {std::move(first), std::move(second)});
    }
    case Grid: {
        LayoutNode first = f.cell();
        LayoutNode second = f.cell();
        LayoutNode third = f.cell();
        LayoutNode fourth = f.lastCell();
        LayoutNode top = split(Qt::Horizontal, {1.0, 1.0}, {std::move(first), std::move(second)});
        LayoutNode bottom =
            split(Qt::Horizontal, {1.0, 1.0}, {std::move(third), std::move(fourth)});
        return split(Qt::Vertical, {1.0, 1.0}, {std::move(top), std::move(bottom)});
    }
    case LargeTop:
    case LargeLeft: {
        // The large cell takes two thirds.
        const bool top = index == LargeTop;
        LayoutNode large = f.cell();
        LayoutNode first = f.cell();
        LayoutNode second = f.lastCell();
        LayoutNode rest = split(top ? Qt::Horizontal : Qt::Vertical, {1.0, 1.0},
                                {std::move(first), std::move(second)});
        return split(top ? Qt::Vertical : Qt::Horizontal, {2.0, 1.0},
                     {std::move(large), std::move(rest)});
    }
    case Tabs:
        return f.tabs();
    case Full:
    default:
        break;
    }
    static_assert(PresetCount == 7, "names() lists every preset");
    return f.lastCell();
}

} // namespace highraven::presets
