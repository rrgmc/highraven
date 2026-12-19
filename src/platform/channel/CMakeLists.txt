# How the other programs talk to the UI that is running.
highraven_add_library(highraven_platform_channel
    Foreground.h
    UiChannel.cpp UiChannel.h)
target_link_libraries(highraven_platform_channel PUBLIC highraven_platform_core Qt6::Network)

if(WIN32)
    target_sources(highraven_platform_channel PRIVATE Foreground_windows.cpp)
    target_link_libraries(highraven_platform_channel PRIVATE User32)
else()
    target_sources(highraven_platform_channel PRIVATE Foreground_posix.cpp)
endif()
