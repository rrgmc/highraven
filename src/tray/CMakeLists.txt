# The icons of the app and of the UI, with their menus.
highraven_add_library(highraven_tray
    MenuHost.cpp MenuHost.h
    ProgramMenu.cpp ProgramMenu.h
    Tray.cpp Tray.h
    TrayGuest.cpp TrayGuest.h
    TrayPicture.cpp TrayPicture.h
    TrayView.cpp TrayView.h)
target_link_libraries(highraven_tray PUBLIC highraven_platform_channel highraven_platform_gui)

# Starts the headless collector for the app, and keeps it running. Links nothing of the collector.
highraven_add_library(highraven_collector_starter
    CollectorProcess.h
    CollectorRole.cpp CollectorRole.h
    CollectorStarter.cpp CollectorStarter.h)
target_link_libraries(highraven_collector_starter PUBLIC highraven_platform_channel highraven_protocol)
if(WIN32)
    target_sources(highraven_collector_starter PRIVATE CollectorProcess_windows.cpp)
else()
    target_sources(highraven_collector_starter PRIVATE CollectorProcess_posix.cpp)
endif()

# The collector's settings, over its API, for the app's settings window. Links nothing of the
# collector.
highraven_add_library(highraven_collector_settings
    CollectorPages.cpp CollectorPages.h)
target_link_libraries(highraven_collector_settings PUBLIC highraven_dialogs)

# Watcher's program with its icon: the one app, which starts the collector.
highraven_add_library(highraven_watcher_tray_core
    AgentsDialog.cpp AgentsDialog.h
    OwnCollector.cpp OwnCollector.h
    WatcherSettingsDialog.cpp WatcherSettingsDialog.h
    WatcherTray.cpp WatcherTray.h
    TrayDialog.h)
target_link_libraries(highraven_watcher_tray_core PUBLIC
    highraven_collector_settings highraven_collector_starter highraven_dialogs highraven_tray
    highraven_watcher_core)
