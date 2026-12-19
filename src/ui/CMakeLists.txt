# The dashboards (docs/design.md, "The UI").
highraven_add_library(highraven_ui
    Banner.cpp Banner.h
    MainWindow.cpp MainWindow.h
    dashboard/Dashboard.cpp dashboard/Dashboard.h
    dashboard/DashboardActions.cpp dashboard/DashboardActions.h
    dashboard/DashboardDialog.cpp dashboard/DashboardDialog.h
    dashboard/DashboardFiles.cpp dashboard/DashboardFiles.h
    dashboard/DashboardStore.cpp dashboard/DashboardStore.h
    dashboard/DashboardPage.cpp dashboard/DashboardPage.h
    dashboard/DashboardTabBar.cpp dashboard/DashboardTabBar.h
    dashboard/DashboardsDialog.cpp dashboard/DashboardsDialog.h
    dashboard/DetachedWindow.cpp dashboard/DetachedWindow.h
    dashboard/LayoutEditor.cpp dashboard/LayoutEditor.h
    dashboard/PanelCellFactory.cpp dashboard/PanelCellFactory.h
    dashboard/PanelTypeList.cpp dashboard/PanelTypeList.h
    dashboard/ToolRow.cpp dashboard/ToolRow.h
    dashboard/UiState.cpp dashboard/UiState.h
    layout/CellFactory.h
    layout/CellFrame.cpp layout/CellFrame.h
    layout/DragMime.cpp layout/DragMime.h
    layout/DropOverlay.cpp layout/DropOverlay.h layout/DropOverlayTarget.h
    layout/HeaderPill.cpp layout/HeaderPill.h
    layout/LayoutNormalise.cpp
    layout/LayoutTree.cpp layout/LayoutTree.h
    layout/LayoutTreeJson.cpp
    layout/LayoutView.cpp layout/LayoutView.h
    layout/LockState.cpp layout/LockState.h
    layout/Presets.cpp layout/Presets.h
    panels/MessagePanel.cpp panels/MessagePanel.h
    panels/PanelRegistry.cpp panels/PanelRegistry.h
    panels/PanelType.h
    panels/PlaceholderPanel.cpp panels/PlaceholderPanel.h
    panels/UnknownPanel.cpp panels/UnknownPanel.h
    style/AppStyle.cpp style/AppStyle.h
    style/ColourChooser.cpp style/ColourChooser.h
    style/Colours.h
    style/Icons.cpp style/Icons.h
    style/MessageView.cpp style/MessageView.h
    style/PaintedIconEngine.h)
target_link_libraries(highraven_ui PUBLIC
    highraven_platform_channel highraven_platform_gui highraven_protocol highraven_ui_data
    Qt6::Network Qt6::Svg Qt6::Widgets)
