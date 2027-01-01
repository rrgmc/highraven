# The collector (docs/collector.md), shared by its tray and headless programs. Never Qt Gui or
# Widgets.
highraven_add_library(highraven_collector_core
    Access.cpp Access.h
    AccountUsage.cpp AccountUsage.h
    Api.cpp Api.h
    ApiRoutes.cpp ApiRoutes.h
    AttentionTable.cpp AttentionTable.h
    Board.cpp Board.h
    Collector.cpp Collector.h
    ClaimDesk.cpp ClaimDesk.h
    ClockAhead.h
    CollectorConfig.cpp CollectorConfig.h
    CollectorMove.cpp CollectorMove.h
    ForgeNews.cpp ForgeNews.h
    ForgePlan.cpp ForgePlan.h
    ForgePoller.cpp ForgePoller.h
    ForgeSession.cpp ForgeSession.h
    ForgeSettings.cpp ForgeSettings.h
    ForgeStatus.cpp ForgeStatus.h
    ForgeStore.cpp ForgeStore.h
    ForgeTables.h
    ForgeView.h
    HttpServer.h
    LiveStream.cpp LiveStream.h
    CategoryCommands.cpp CategoryCommands.h
    MachineCommands.cpp MachineCommands.h
    MachineLoads.cpp MachineLoads.h
    Machines.cpp Machines.h
    MachinesCopy.cpp MachinesCopy.h
    MachineStore.cpp MachineStore.h
    Schema.cpp Schema.h
    MoveDesk.cpp MoveDesk.h
    Ntfy.cpp Ntfy.h
    OwnerConnection.cpp OwnerConnection.h
    PairingDesk.cpp PairingDesk.h
    PhoneDesk.cpp PhoneDesk.h
    PrimaryConnection.cpp PrimaryConnection.h
    PrimaryCopy.cpp PrimaryCopy.h
    PrimaryMarks.cpp PrimaryMarks.h
    QtHttpServer.cpp QtHttpServer.h
    ReplacedPrimary.cpp ReplacedPrimary.h
    RequestGuard.cpp RequestGuard.h
    ServiceCommand.h
    ServiceInstall.cpp ServiceInstall.h
    SessionTimeline.cpp SessionTimeline.h
    SettingsCopy.cpp SettingsCopy.h
    SettingsDesk.cpp SettingsDesk.h
    SocketOptions.h
    StateRules.cpp StateRules.h
    StatusCommand.cpp StatusCommand.h
    StatusNews.cpp StatusNews.h
    StepDown.cpp StepDown.h
    StepTimes.cpp StepTimes.h
    Store.cpp Store.h
    StoreError.h
    Waits.cpp Waits.h)
target_link_libraries(highraven_collector_core PUBLIC
    highraven_discovery highraven_forge highraven_paired highraven_platform_channel
    highraven_platform_core highraven_protocol highraven_qrcode highraven_secure Qt6::Core Qt6::HttpServer
    Qt6::Network Qt6::Sql)

if(WIN32)
    target_sources(highraven_collector_core PRIVATE
        ServiceCommand_windows.cpp SocketOptions_windows.cpp)
    target_link_libraries(highraven_collector_core PRIVATE Ws2_32)
elseif(APPLE)
    target_sources(highraven_collector_core PRIVATE
        ServiceCommand_other.cpp SocketOptions_mac.cpp)
else()
    target_sources(highraven_collector_core PRIVATE
        ServiceCommand_other.cpp SocketOptions_linux.cpp)
endif()
