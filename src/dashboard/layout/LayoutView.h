// Copied from src/layout/LayoutView.h of mirante-core (https://github.com/rrgmc/mirante-core), and
// adapted. Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/LayoutTree.h"

#include <QColor>
#include <QWidget>

#include <memory>
#include <optional>
#include <vector>

namespace highraven
{

class CellFactory;

// Shows one layout tree: QSplitter for splits, QTabWidget for tabs, and a
// widget from the CellFactory for each cell.
//
// The view never changes the model. It reports user changes with signals, and
// its owner passes the new tree back through setTree().
class LayoutView : public QWidget
{
    Q_OBJECT

public:
    // The factory must outlive the view.
    explicit LayoutView(CellFactory *factory, QWidget *parent = nullptr);
    ~LayoutView() override;

    // Shows a tree. If it has the same shape as the current one, only sizes and
    // current tabs change, and CellFactory::updateCell() is told of changed
    // panels. Otherwise the widgets are rebuilt, and cell widgets
    // are moved to their new place instead of being made again.
    void setTree(const LayoutNode &tree);
    const LayoutNode &tree() const;

    // Edit mode is on while the dashboard is unlocked.
    void setEditMode(bool on);
    bool editMode() const;

    // Of what is behind the view, which the tabs are on, and the panels whose background follows
    // it. None is that of the system.
    void setFrameColor(const QColor &color);

    QWidget *cellAt(const NodePath &path) const;
    // The widget of any node: a cell, a splitter or a tab widget.
    QWidget *widgetAt(const NodePath &path) const;
    std::optional<NodePath> pathOf(const QWidget *cell) const;
    std::vector<QWidget *> visibleCells() const; // skips cells in hidden tabs
    // Opens every tab that the cell is in.
    void bringToFront(const NodePath &path);

    // Takes a cell widget out of its place, for maximizing, and leaves a gap
    // until reattachCell() puts it back.
    QWidget *detachCell(const NodePath &path);
    void reattachCell(QWidget *cell);

signals:
    // The user resized a split or changed a tab. Sizes are reported 300 ms
    // after the last splitter move.
    void treeEdited(const highraven::LayoutNode &tree);

    void cellMenuRequested(const highraven::NodePath &path, const QPoint &globalPos);
    void tabMenuRequested(const highraven::NodePath &tabsPath, int index, const QPoint &globalPos);
    // The + button of a tab group, shown in edit mode, was clicked.
    void tabAddRequested(const highraven::NodePath &tabsPath);
    // A drag of a node started in edit mode: a cell by its header, a tab by
    // its tab, or a whole tab group by the empty part of its tab bar.
    void cellDragStarted(const highraven::NodePath &path);
    // A drag of a node or of a new panel came over the view while edit mode is off. If it is
    // turned on now, the drag goes on as if it had been on.
    void draggedOverLocked();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
