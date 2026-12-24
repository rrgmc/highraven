# The web page of a session in a window of ours, with Qt WebEngine (docs/design.md, "The page in a
# window of High Raven"). Only the UI links it, and only where HIGHRAVEN_WEB is on.
highraven_add_library(highraven_web
    AccessibilityGuard.h
    PageDialog.cpp PageDialog.h
    SessionPage.cpp SessionPage.h
    SessionPages.cpp SessionPages.h
    WebPage.cpp WebPage.h
    WebProfiles.cpp WebProfiles.h
    WorkingFolder.h)
target_link_libraries(highraven_web PUBLIC
    highraven_platform_core highraven_ui highraven_ui_data
    Qt6::WebEngineWidgets)

if(WIN32)
    target_sources(highraven_web PRIVATE AccessibilityGuard.cpp WorkingFolder_windows.cpp)
elseif(APPLE)
    target_sources(highraven_web PRIVATE AccessibilityGuard_mac.mm WorkingFolder.cpp)
else()
    target_sources(highraven_web PRIVATE AccessibilityGuard.cpp WorkingFolder.cpp)
endif()
