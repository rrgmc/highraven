# What differs between the systems and shows nothing: files, locks, signals, the console, and the
# paths built on them. Qt Core only, so that the headless programs can use all of it.
highraven_add_library(highraven_platform_core
    Administrator.h
    AppPaths.cpp AppPaths.h
    Autostart.cpp Autostart.h
    ChildProcess.cpp ChildProcess.h
    Console.h
    DetachedStart.h
    EcAppLog.cpp EcAppLog.h
    InstanceLock.cpp InstanceLock.h
    LaunchAgentAutostart.cpp LaunchAgentAutostart.h
    LineReader.cpp LineReader.h
    LogFile.cpp LogFile.h
    Pace.cpp Pace.h
    PrivateFiles.h
    PrivateWrite.h
    ProcessIdentity.cpp ProcessIdentity.h
    ProcessTree.h
    ProcessWait.h
    ProcessWatch.cpp ProcessWatch.h
    Programs.cpp Programs.h
    Resident.cpp Resident.h
    RunKeyAutostart.cpp RunKeyAutostart.h
    ServiceControl.cpp ServiceControl.h
    ServiceRun.h
    ServiceStates.cpp ServiceStates.h
    SessionVariables.cpp SessionVariables.h
    SignInPath.cpp SignInPath.h
    StartOptions.cpp StartOptions.h
    SteadyClock.cpp SteadyClock.h
    StopSignals.h
    SystemChanges.cpp SystemChanges.h
    SystemFolders.h
    SystemLoad.cpp SystemLoad.h
    UserRegistry.h
    WallClock.cpp WallClock.h
    XdgAutostart.cpp XdgAutostart.h)
target_link_libraries(highraven_platform_core
    PUBLIC highraven_version Qt6::Core
    PRIVATE ecapplogcpp-static)

if(WIN32)
    target_sources(highraven_platform_core PRIVATE
        AccessList_windows.cpp AccessList_windows.h
        Administrator_windows.cpp
        Autostart_windows.cpp
        Console_windows.cpp
        DetachedStart_windows.cpp
        InstanceLock_windows.cpp
        PrivateFiles_windows.cpp
        PrivateWrite_windows.cpp
        ProcessIdentity_windows.cpp
        ProcessTree_windows.cpp
        ProcessWait_windows.cpp
        Programs_windows.cpp
        ServiceControl_windows.cpp
        ServiceRun_windows.cpp
        SignInPath_windows.cpp
        StopSignals_windows.cpp
        SystemFolders_windows.cpp
        SystemLoad_windows.cpp
        UserRegistry_windows.cpp)
    target_link_libraries(highraven_platform_core PRIVATE Advapi32 Ole32 Shell32 User32 Userenv)
else()
    target_sources(highraven_platform_core PRIVATE
        AccessList_posix.h
        Console_posix.cpp
        DetachedStart_posix.cpp
        FileLinks_posix.cpp FileLinks_posix.h
        InstanceLock_posix.cpp
        PrivateFiles_posix.cpp
        PrivateWrite_posix.cpp
        ProcessTree_posix.cpp
        SignInPath_posix.cpp
        StopSignals_posix.cpp
        SystemFolders_posix.cpp)
    if(APPLE)
        target_sources(highraven_platform_core PRIVATE
            AccessList_mac.cpp Autostart_mac.cpp ProcessIdentity_mac.cpp ProcessWait_mac.cpp
            Programs_mac.cpp SystemLoad_mac.cpp)
    else()
        target_sources(highraven_platform_core PRIVATE
            AccessList_linux.cpp Autostart_linux.cpp ProcessIdentity_linux.cpp
            ProcessWait_linux.cpp Programs_linux.cpp SystemLoad_linux.cpp)
    endif()
endif()
