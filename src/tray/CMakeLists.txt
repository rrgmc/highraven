# The icons of Reporter and of the collector, with their menus.
highraven_add_library(highraven_tray
    Tray.cpp Tray.h
    TrayPicture.cpp TrayPicture.h
    TrayView.cpp TrayView.h)
target_link_libraries(highraven_tray PUBLIC highraven_platform_gui)

# Each over the library of its program.
highraven_add_library(highraven_reporter_tray_core
    AgentsDialog.cpp AgentsDialog.h
    ReporterSettingsDialog.cpp ReporterSettingsDialog.h
    ReporterTray.cpp ReporterTray.h
    TrayDialog.h)
target_link_libraries(highraven_reporter_tray_core PUBLIC
    highraven_dialogs highraven_tray highraven_reporter_core)
highraven_add_library(highraven_collector_tray_core
    CollectorSettingsDialog.cpp CollectorSettingsDialog.h
    CollectorTray.cpp CollectorTray.h
    TrayDialog.h)
target_link_libraries(highraven_collector_tray_core PUBLIC
    highraven_collector_core highraven_dialogs highraven_tray)
