# The hook's code: the C++ library and the system only, never Qt.
set(CMAKE_AUTOMOC OFF)

set(sources
    HandOver.cpp HandOver.h
    HookAncestors.h
    HookJson.cpp HookJson.h
    HookOptions.cpp HookOptions.h
    HookOutput.h
    HookPaths.cpp HookPaths.h
    HookSettings.cpp HookSettings.h
    HookSocket.h
    HookSpool.cpp HookSpool.h
    HookSystem.cpp HookSystem.h)
if(WIN32)
    list(APPEND sources HookAncestors_windows.cpp HookOutput_windows.cpp HookSocket_windows.cpp
        HookSystem_windows.cpp)
    set(system Ws2_32 User32 Advapi32 ntdll)
else()
    list(APPEND sources HookOutput_posix.cpp HookSocket_posix.cpp HookSystem_posix.cpp)
    if(APPLE)
        list(APPEND sources HookAncestors_mac.cpp)
    else()
        list(APPEND sources HookAncestors_linux.cpp)
    endif()
    set(system)
endif()

highraven_add_library(highraven_hook_core ${sources})
target_link_libraries(highraven_hook_core PUBLIC highraven_version ${system})

if(WIN32)
    # The hook carries its C runtime, so that nothing has to be loaded or installed for it. Qt does
    # not, so its tests link a copy built as they are.
    set_target_properties(highraven_hook_core PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    highraven_add_library(highraven_hook_core_for_tests ${sources})
    target_link_libraries(highraven_hook_core_for_tests PUBLIC highraven_version ${system})
else()
    add_library(highraven_hook_core_for_tests ALIAS highraven_hook_core)
endif()
