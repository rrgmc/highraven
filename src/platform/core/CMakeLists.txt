# What differs between the systems and shows nothing: files, locks, signals, the console, and the
# paths built on them. Qt Core only, so that the headless programs can use all of it.
highraven_add_library(highraven_platform_core
    AppPaths.cpp AppPaths.h
    ChildProcess.cpp ChildProcess.h
    Console.h
    DetachedStart.h
    InstanceLock.cpp InstanceLock.h
    LineReader.cpp LineReader.h
    LogFile.cpp LogFile.h
    PrivateFiles.h
    PrivateWrite.cpp PrivateWrite.h
    ProcessTree.h
    Resident.cpp Resident.h
    SessionVariables.cpp SessionVariables.h
    StartOptions.cpp StartOptions.h
    StopSignals.h
    SystemFolders.h)
target_link_libraries(highraven_platform_core PUBLIC highraven_version Qt6::Core)

if(WIN32)
    target_sources(highraven_platform_core PRIVATE
        Console_windows.cpp
        DetachedStart_windows.cpp
        InstanceLock_windows.cpp
        PrivateFiles_windows.cpp
        ProcessTree_windows.cpp
        StopSignals_windows.cpp
        SystemFolders_windows.cpp)
    target_link_libraries(highraven_platform_core PRIVATE Advapi32 Shell32 User32)
else()
    target_sources(highraven_platform_core PRIVATE
        Console_posix.cpp
        DetachedStart_posix.cpp
        InstanceLock_posix.cpp
        PrivateFiles_posix.cpp
        ProcessTree_posix.cpp
        StopSignals_posix.cpp
        SystemFolders_posix.cpp)
endif()
