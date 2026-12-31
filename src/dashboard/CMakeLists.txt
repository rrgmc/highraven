# The dashboards, for any app that brings its own panels: the layout and its editor, the interface of
# a panel, and the files. It knows nothing of sessions, and links only Qt and what is in src/look
# (docs/milestones.md, "M28 The dashboard as a library"). tests/links checks both.
highraven_add_library(highraven_dashboard
    Dashboard.cpp Dashboard.h
    DashboardDialog.cpp DashboardDialog.h
    DashboardDisplay.cpp DashboardDisplay.h
    DashboardPage.cpp DashboardPage.h
    DashboardRules.h
    DashboardStore.cpp DashboardStore.h
    DashboardTabBar.cpp DashboardTabBar.h
    EditBar.cpp EditBar.h
    LayoutEditor.cpp LayoutEditor.h
    PanelCellFactory.cpp PanelCellFactory.h
    PanelTypeList.cpp PanelTypeList.h
    layout/CellFactory.h
    layout/CellFrame.cpp layout/CellFrame.h
    layout/DragMime.cpp layout/DragMime.h
    layout/DropOverlay.cpp layout/DropOverlay.h layout/DropOverlayTarget.h
    layout/HeaderPill.cpp layout/HeaderPill.h
    layout/LayoutNormalize.cpp
    layout/LayoutTree.cpp layout/LayoutTree.h
    layout/LayoutTreeJson.cpp
    layout/LayoutView.cpp layout/LayoutView.h
    layout/LockState.cpp layout/LockState.h
    layout/Presets.cpp layout/Presets.h
    layout/TabCount.cpp layout/TabCount.h
    panels/MessagePanel.cpp panels/MessagePanel.h
    panels/PanelDialog.cpp panels/PanelDialog.h
    panels/PanelLook.h
    panels/PanelLookForm.cpp panels/PanelLookForm.h
    panels/PanelRegistry.cpp panels/PanelRegistry.h
    panels/PanelType.cpp panels/PanelType.h
    panels/UnknownPanel.cpp panels/UnknownPanel.h)
target_link_libraries(highraven_dashboard PUBLIC highraven_look Qt6::Widgets)
