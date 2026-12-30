# What the panels show, without a widget: the connection to the collector, the one copy of its
# sessions, and the models made from it.
highraven_add_library(highraven_ui_data
    ActivityLoader.cpp ActivityLoader.h
    ActivityModel.cpp ActivityModel.h
    CollectorChoice.h
    CollectorClient.cpp CollectorClient.h
    CollectorData.cpp CollectorData.h
    ComputersModel.cpp ComputersModel.h
    ForgeDesk.cpp ForgeDesk.h
    GroupColors.cpp GroupColors.h
    HoursModel.cpp HoursModel.h
    LinkTemplates.cpp LinkTemplates.h
    NoticeMarks.cpp NoticeMarks.h
    OldProjects.cpp OldProjects.h
    OldSettings.cpp OldSettings.h
    PairedChoice.cpp PairedChoice.h
    PanelSettings.cpp PanelSettings.h
    Refresher.cpp Refresher.h
    RowModel.h
    SessionColumnModel.cpp SessionColumnModel.h
    SessionContext.h
    SessionCounts.cpp SessionCounts.h
    SessionLayouts.cpp SessionLayouts.h
    SessionListModel.cpp SessionListModel.h
    SessionLook.cpp SessionLook.h
    SessionSearch.cpp SessionSearch.h
    SessionTurns.cpp SessionTurns.h
    TellingEntries.cpp TellingEntries.h
    Subagents.cpp Subagents.h
    SymbolLook.h
    Texts.cpp Texts.h
    TimelineModel.cpp TimelineModel.h
    UsageModel.cpp UsageModel.h)
target_link_libraries(highraven_ui_data PUBLIC
    highraven_forge highraven_paired highraven_platform_core highraven_protocol highraven_secure
    Qt6::Core Qt6::Network)
