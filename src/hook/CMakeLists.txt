# The hook's code: the C++ library and the system only, never Qt.
set(CMAKE_AUTOMOC OFF)

set(sources
    HookOptions.cpp HookOptions.h
    HookOutput.h
    HookPaths.cpp HookPaths.h
    HookSystem.h)
if(WIN32)
    list(APPEND sources HookOutput_windows.cpp HookSystem_windows.cpp)
else()
    list(APPEND sources HookOutput_posix.cpp HookSystem_posix.cpp)
endif()

highraven_add_library(highraven_hook_core ${sources})
target_link_libraries(highraven_hook_core PUBLIC highraven_version)

if(WIN32)
    # The hook carries its C runtime, so that nothing has to be loaded or installed for it. Qt does
    # not, so its tests link a copy built as they are.
    set_target_properties(highraven_hook_core PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    highraven_add_library(highraven_hook_core_for_tests ${sources})
    target_link_libraries(highraven_hook_core_for_tests PUBLIC highraven_version)
else()
    add_library(highraven_hook_core_for_tests ALIAS highraven_hook_core)
endif()
