// Copied from src/layout/LayoutEditor.h of mirante-core (https://github.com/rrgmc/mirante-core),
// and adapted: it edits the dashboards of a DashboardStore, and adds and duplicates panels.
// Copyright (c) 2026 Rangel Reale, MIT license: licenses/mirante-core.txt
#pragma once

#include "dashboard/layout/DragMime.h"
#include "dashboard/layout/DropOverlay.h"
#include "dashboard/layout/LayoutTree.h"

#include <QObject>

#include <functional>
#include <memory>

namespace highraven
{

class DashboardStore;
class LayoutView;
class PanelRegistry;

// Turns the commands of the menus, and drops, into edits of a layout, and stores the result. One
// serves every window, so a panel can be dragged from one into another.
class LayoutEditor : public QObject
{
    Q_OBJECT

public:
    // `countText` is the command in the menu of a tab that shows its number, such as "Show Session
    // Count": only the app knows what its lists hold.
    LayoutEditor(DashboardStore &store, const PanelRegistry &registry, const QString &countText,
                 QObject *parent = nullptr);
    ~LayoutEditor() override;

    // What the menu of a cell asks of the page around the view.
    struct Page {
        std::function<void(QWidget *cell)> toggleMaximized;
        std::function<bool(QWidget *cell)> isMaximized;
        // Whether all panels hide their title bars. Then the menu does not offer that for one.
        std::function<bool()> hidesTitleBars;
    };

    // Connects a view that shows the dashboard: its menus, drags, drops and the user's changes of
    // sizes and tabs. It is forgotten when it is destroyed.
    void attach(LayoutView *view, const QString &dashboard, Page page = {});

    // The commands of the cell and tab menus. The menus ask before one that removes a panel; these
    // do not.
    enum class CellCommand {
        SplitRight,
        SplitDown,
        WrapInTabs,
        AddTab,
        Duplicate, // a copy of the panel beside it, or in the next tab
        ClearCell,
        RemoveCell
    };
    // AddTab inserts an empty tab after the given one. Delete removes the tab with its content.
    // Ungroup unwraps a tab group with one tab: the tab's content takes the group's place.
    enum class TabCommand { AddTab, Delete, MoveLeft, MoveRight, Ungroup };

    void cellCommand(const QString &dashboard, const NodePath &path, CellCommand command);
    void tabCommand(const QString &dashboard, const NodePath &tabsPath, int index,
                    TabCommand command);
    void renameTab(const QString &dashboard, const NodePath &tabsPath, int index,
                   const QString &title);
    // Whether the tab shows how many items the first list in it that counts them has.
    void setTabCounted(const QString &dashboard, const NodePath &tabsPath, int index,
                       bool isCounted);

    // Applies a drop, or a click in the list of panel types. False if it is not possible there.
    bool drop(const QString &dashboard, const DropTarget &target, const DragPayload &payload);

    // Drags a panel of that type out of the list of panel types. Returns when the drag is over.
    void dragNewPanel(QWidget *source, const QString &type);

    // The title of a tab made for a panel.
    QString tabTitle(const Panel &panel) const;

    // Asks the user before a panel is removed. Tests replace it.
    void setConfirm(std::function<bool(QWidget *parent, const QString &question)> confirm);

private:
    struct Private;
    std::unique_ptr<Private> d;
};

} // namespace highraven
