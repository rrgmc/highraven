# The dashboards, the panels and the windows (docs/design.md, "The UI").
highraven_add_library(highraven_ui
    AppLinksPage.cpp AppLinksPage.h
    AppToolBar.cpp AppToolBar.h
    AppTray.cpp AppTray.h
    Banner.cpp Banner.h
    ChangelogDialog.cpp ChangelogDialog.h
    CollectorButton.cpp CollectorButton.h
    CollectorCommands.cpp CollectorCommands.h
    CollectorMenu.cpp CollectorMenu.h
    DockCounts.cpp DockCounts.h
    ForgeBanner.cpp ForgeBanner.h
    HiddenBanner.cpp HiddenBanner.h
    MainWindow.cpp MainWindow.h
    NotificationsButton.cpp NotificationsButton.h
    OfferBanner.cpp OfferBanner.h
    PageLimits.h
    PanelPopup.cpp PanelPopup.h
    QuickFilters.cpp QuickFilters.h
    ReleaseNotesView.cpp ReleaseNotesView.h
    SettingsDialog.cpp SettingsDialog.h
    SettledNotices.cpp SettledNotices.h
    UiSettings.cpp UiSettings.h
    UpdateDialog.cpp UpdateDialog.h
    UpdateNotifier.cpp UpdateNotifier.h
    UsagePopup.cpp UsagePopup.h
    WindowColor.cpp WindowColor.h
    WindowMenu.cpp WindowMenu.h
    dashboard/Dashboard.cpp dashboard/Dashboard.h
    dashboard/DashboardActions.cpp dashboard/DashboardActions.h
    dashboard/DashboardDialog.cpp dashboard/DashboardDialog.h
    dashboard/DashboardFiles.cpp dashboard/DashboardFiles.h
    dashboard/DashboardFilterDialog.cpp dashboard/DashboardFilterDialog.h
    dashboard/DashboardRules.h
    dashboard/DashboardStore.cpp dashboard/DashboardStore.h
    dashboard/DashboardPage.cpp dashboard/DashboardPage.h
    dashboard/DashboardTabBar.cpp dashboard/DashboardTabBar.h
    dashboard/DashboardsDialog.cpp dashboard/DashboardsDialog.h
    dashboard/DetachedWindow.cpp dashboard/DetachedWindow.h
    dashboard/EditBar.cpp dashboard/EditBar.h
    dashboard/LayoutEditor.cpp dashboard/LayoutEditor.h
    dashboard/ListLayouts.cpp dashboard/ListLayouts.h
    dashboard/PageTabs.cpp dashboard/PageTabs.h
    dashboard/PanelCellFactory.cpp dashboard/PanelCellFactory.h
    dashboard/PanelTypeList.cpp dashboard/PanelTypeList.h
    dashboard/SessionDashboardRules.cpp dashboard/SessionDashboardRules.h
    dashboard/ToolRow.cpp dashboard/ToolRow.h
    dashboard/UiState.cpp dashboard/UiState.h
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
    panels/ActivityPanel.cpp panels/ActivityPanel.h
    panels/ComputersPanel.cpp panels/ComputersPanel.h
    panels/DataPanel.cpp panels/DataPanel.h
    panels/DataPanelTypes.cpp panels/DataPanelTypes.h
    panels/HoursPanel.cpp panels/HoursPanel.h
    panels/MessagePanel.cpp panels/MessagePanel.h
    panels/NotificationsPanel.cpp panels/NotificationsPanel.h
    panels/PanelDialog.cpp panels/PanelDialog.h
    panels/PanelLook.h
    panels/PanelLookForm.cpp panels/PanelLookForm.h
    panels/PanelRegistry.cpp panels/PanelRegistry.h
    panels/PanelType.cpp panels/PanelType.h
    panels/SessionCountsPanel.cpp panels/SessionCountsPanel.h
    panels/SessionDetailsPanel.cpp panels/SessionDetailsPanel.h
    panels/SessionListPanel.cpp panels/SessionListPanel.h
    panels/UnknownPanel.cpp panels/UnknownPanel.h
    panels/UsagePanel.cpp panels/UsagePanel.h
    rows/ActivityDelegate.cpp rows/ActivityDelegate.h
    rows/BusyMotion.cpp rows/BusyMotion.h
    rows/ComputersDelegate.cpp rows/ComputersDelegate.h
    rows/CountsBoard.cpp rows/CountsBoard.h
    rows/FieldColumns.cpp rows/FieldColumns.h
    rows/FieldPills.cpp rows/FieldPills.h
    rows/HoursDelegate.cpp rows/HoursDelegate.h
    rows/GroupTabBar.cpp rows/GroupTabBar.h
    rows/NoticePicture.cpp rows/NoticePicture.h
    rows/PartsWidget.cpp rows/PartsWidget.h
    rows/RowDelegate.cpp rows/RowDelegate.h
    rows/RowDrawing.cpp rows/RowDrawing.h
    rows/RowListView.cpp rows/RowListView.h
    rows/SessionColumns.cpp rows/SessionColumns.h
    rows/SessionColumnView.cpp rows/SessionColumnView.h
    rows/SessionDelegate.cpp rows/SessionDelegate.h
    rows/SessionLines.cpp rows/SessionLines.h
    rows/SessionParts.cpp rows/SessionParts.h
    rows/ShareMeter.cpp rows/ShareMeter.h
    rows/TimelineDelegate.cpp rows/TimelineDelegate.h
    rows/UsageDelegate.cpp rows/UsageDelegate.h
    sessions/AccountsDialog.cpp sessions/AccountsDialog.h
    sessions/AttentionNoteDialog.cpp sessions/AttentionNoteDialog.h
    sessions/ComputersSettingsDialog.cpp sessions/ComputersSettingsDialog.h
    sessions/CountsPreview.cpp sessions/CountsPreview.h
    sessions/FilterAround.cpp sessions/FilterAround.h
    sessions/FilterBand.cpp sessions/FilterBand.h
    sessions/FilterDialog.cpp sessions/FilterDialog.h
    sessions/FilterForm.cpp sessions/FilterForm.h
    sessions/GroupEditor.cpp sessions/GroupEditor.h
    sessions/FoundIconsDialog.cpp sessions/FoundIconsDialog.h
    sessions/IconPicker.cpp sessions/IconPicker.h
    sessions/LayoutPreview.cpp sessions/LayoutPreview.h
    sessions/NextSession.cpp sessions/NextSession.h
    sessions/OpenPlan.cpp sessions/OpenPlan.h
    sessions/PanelSettingsDialog.cpp sessions/PanelSettingsDialog.h
    sessions/PlainSettingsDialog.cpp sessions/PlainSettingsDialog.h
    sessions/PillLookEditor.cpp sessions/PillLookEditor.h
    sessions/PillsDialog.cpp sessions/PillsDialog.h
    sessions/PreviewSessions.cpp sessions/PreviewSessions.h
    sessions/SelectionSeen.cpp sessions/SelectionSeen.h
    sessions/SessionCommands.cpp sessions/SessionCommands.h
    sessions/SessionDetails.cpp sessions/SessionDetails.h
    sessions/SessionLayoutDialog.cpp sessions/SessionLayoutDialog.h
    sessions/SessionLayoutsDialog.cpp sessions/SessionLayoutsDialog.h
    sessions/SessionView.cpp sessions/SessionView.h
    sessions/SessionWindows.cpp sessions/SessionWindows.h
    sessions/TerminalShower.cpp sessions/TerminalShower.h
    sessions/UsageSettingsDialog.cpp sessions/UsageSettingsDialog.h
    sessions/ValueChip.cpp sessions/ValueChip.h
    style/AndroidIcon.cpp style/AndroidIcon.h
    style/CommandButton.cpp style/CommandButton.h
    style/FlowLayout.cpp style/FlowLayout.h
    style/IconFinder.cpp style/IconFinder.h
    style/IconLibrary.cpp style/IconLibrary.h
    style/Icons.cpp style/Icons.h
    style/ImageFile.cpp style/ImageFile.h
    style/ImageIcon.cpp style/ImageIcon.h
    style/MessageView.cpp style/MessageView.h
    style/NoteBar.cpp style/NoteBar.h
    style/PopupFrame.cpp style/PopupFrame.h)
target_link_libraries(highraven_ui PUBLIC
    highraven_dialogs highraven_notices highraven_platform_channel highraven_platform_gui
    highraven_platform_terminal
    highraven_protocol highraven_tray highraven_ui_data highraven_version
    shared::update_check
    Qt6::Network Qt6::Svg Qt6::Widgets)
qt_add_resources(highraven_ui pillicons
    PREFIX /pills
    BASE ${PROJECT_SOURCE_DIR}/resources/icons
    FILES ${PROJECT_SOURCE_DIR}/resources/icons/icons.tsv)
