# No Qt, so it does not use highraven_add_program().
set(CMAKE_AUTOMOC OFF)
add_executable(highraven-hook)
target_link_libraries(highraven-hook PRIVATE highraven_hook_core)
highraven_compile_options(highraven-hook)
highraven_windows_resources(highraven-hook DESCRIPTION "High Raven hook")
target_sources(highraven-hook PRIVATE hook.cpp hook.h)

if(WIN32)
    target_sources(highraven-hook PRIVATE main_windows.cpp)
    # No console: Windows would make one for every call, which takes 10 ms.
    target_link_options(highraven-hook PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup)
    # Needed only when nothing listens, so loaded only then.
    target_link_libraries(highraven-hook PRIVATE delayimp)
    target_link_options(highraven-hook PRIVATE /DELAYLOAD:user32.dll /DELAYLOAD:advapi32.dll)
    set_target_properties(highraven-hook PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
else()
    target_sources(highraven-hook PRIVATE main_posix.cpp)
endif()
