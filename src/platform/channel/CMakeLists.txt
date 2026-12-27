# How our programs talk to each other on one machine.
highraven_add_library(highraven_platform_channel
    AutostartCommand.cpp AutostartCommand.h
    Channel.cpp Channel.h
    Foreground.h
    ProgramChannel.cpp ProgramChannel.h
    SessionLink.cpp SessionLink.h
    SharedIcon.cpp SharedIcon.h
    SharedMenu.cpp SharedMenu.h
    StopProgram.cpp StopProgram.h
    TakeOver.cpp TakeOver.h
    UiChannel.cpp UiChannel.h
    UiOpener.cpp UiOpener.h)
target_link_libraries(highraven_platform_channel PUBLIC highraven_platform_core Qt6::Network)

if(WIN32)
    target_sources(highraven_platform_channel PRIVATE
        Channel_windows.cpp Foreground_windows.cpp UiStart_other.cpp)
    target_link_libraries(highraven_platform_channel PRIVATE Advapi32 User32)
elseif(APPLE)
    target_sources(highraven_platform_channel PRIVATE
        Channel_posix.cpp Foreground_posix.cpp PeerUser.h PeerUser_mac.cpp UiStart_mac.cpp)
else()
    target_sources(highraven_platform_channel PRIVATE
        Channel_posix.cpp Foreground_posix.cpp PeerUser.h PeerUser_linux.cpp UiStart_other.cpp)
endif()
