# The system's notifications, and how long ago its user was there to see them. No Qt Gui: on
# Windows and Linux the headless Reporter shows them too.
highraven_add_library(highraven_platform_notify
    IdleTime.cpp IdleTime.h
    Notifier.cpp Notifier.h)
target_link_libraries(highraven_platform_notify PUBLIC
    highraven_platform_core highraven_protocol Qt6::Core)

if(WIN32)
    target_sources(highraven_platform_notify PRIVATE
        IdleTime_windows.cpp
        Notifier_windows.cpp
        ToastSetup.cpp ToastSetup.h)
    target_compile_options(highraven_platform_notify PRIVATE /EHsc) # C++/WinRT needs it
    target_link_libraries(highraven_platform_notify PRIVATE highraven_platform_channel User32 windowsapp)
elseif(APPLE)
    target_sources(highraven_platform_notify PRIVATE IdleTime_mac.mm Notifier_mac.mm)
    target_link_libraries(highraven_platform_notify PRIVATE
        "-framework CoreGraphics" "-framework Foundation" "-framework IOKit"
        "-framework UserNotifications")
else()
    target_sources(highraven_platform_notify PRIVATE IdleTime_linux.cpp Notifier_linux.cpp)
    target_link_libraries(highraven_platform_notify PRIVATE Qt6::DBus)
endif()
