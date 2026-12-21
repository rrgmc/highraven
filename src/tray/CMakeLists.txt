# The icons of Reporter and of the collector, with their menus.
highraven_add_library(highraven_tray
    Tray.cpp Tray.h
    TrayPicture.cpp TrayPicture.h
    TrayView.cpp TrayView.h)
target_link_libraries(highraven_tray PUBLIC highraven_platform_gui)

# Starts the headless collector for the app, and keeps it running. Links nothing of the collector.
highraven_add_library(highraven_collector_starter
    CollectorProcess.h
    CollectorRole.cpp CollectorRole.h
    CollectorStarter.cpp CollectorStarter.h)
target_link_libraries(highraven_collector_starter PUBLIC highraven_platform_channel)
if(WIN32)
    target_sources(highraven_collector_starter PRIVATE CollectorProcess_windows.cpp)
else()
    target_sources(highraven_collector_starter PRIVATE CollectorProcess_posix.cpp)
endif()

# The collector's settings, over its API, for both settings windows. Links nothing of the collector.
highraven_add_library(highraven_collector_settings
    CollectorPages.cpp CollectorPages.h
    CollectorSettingsDialog.cpp CollectorSettingsDialog.h)
target_link_libraries(highraven_collector_settings PUBLIC highraven_dialogs)

# Each over the library of its program. Reporter's is the one app, which starts the collector.
highraven_add_library(highraven_reporter_tray_core
    AgentsDialog.cpp AgentsDialog.h
    OwnCollector.cpp OwnCollector.h
    ReporterSettingsDialog.cpp ReporterSettingsDialog.h
    ReporterTray.cpp ReporterTray.h
    TrayDialog.h)
target_link_libraries(highraven_reporter_tray_core PUBLIC
    highraven_collector_settings highraven_collector_starter highraven_dialogs highraven_tray
    highraven_reporter_core)
highraven_add_library(highraven_collector_tray_core
    CollectorTray.cpp CollectorTray.h
    TrayDialog.h)
target_link_libraries(highraven_collector_tray_core PUBLIC
    highraven_collector_core highraven_collector_settings highraven_dialogs highraven_tray)
