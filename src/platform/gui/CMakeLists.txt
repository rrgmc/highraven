# What differs between the systems and is seen: the tray, notifications, windows. The headless
# programs never link it.
highraven_add_library(highraven_platform_gui
    AppPicture.cpp AppPicture.h
    Desktop.cpp Desktop.h
    GlobalHotkey.cpp GlobalHotkey.h
    GuiApplication.cpp GuiApplication.h
    NoticePicture.cpp NoticePicture.h
    TrayIcon.h
    WindowPlacement.cpp WindowPlacement.h)
target_link_libraries(highraven_platform_gui PUBLIC highraven_platform_core Qt6::Widgets)

if(WIN32)
    target_sources(highraven_platform_gui PRIVATE Desktop_windows.cpp GlobalHotkey_windows.cpp TrayIcon.cpp)
    target_link_libraries(highraven_platform_gui PRIVATE Dwmapi Ole32 Shlwapi User32)
elseif(APPLE)
    target_sources(highraven_platform_gui PRIVATE
        Desktop_mac.mm GlobalHotkey_mac.mm TrayIcon_mac.mm)
    target_link_libraries(highraven_platform_gui PRIVATE "-framework AppKit" "-framework Carbon")
else()
    target_sources(highraven_platform_gui PRIVATE Desktop_linux.cpp GlobalHotkey_linux.cpp TrayIcon.cpp)
endif()
