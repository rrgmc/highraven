# Throwaway programs for M0 (docs/milestones.md): the hook and a stand-in for Reporter. No Qt.
cmake_minimum_required(VERSION 3.21)
project(highraven_m0_hook CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # no CRT DLL to load

if(WIN32)
  set(platform platform_windows.cpp)
else()
  set(platform platform_posix.cpp)
endif()
find_package(Threads REQUIRED)

add_executable(m0-hook hook.cpp ${platform})
add_executable(m0-listener listener.cpp ${platform})
target_link_libraries(m0-listener PRIVATE Threads::Threads)
set(all m0-hook m0-listener)

if(WIN32)
  # The same hook built for the GUI subsystem: Windows gives it no console.
  add_executable(m0-hookw hook.cpp ${platform})
  target_link_options(m0-hookw PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  list(APPEND all m0-hookw)
  foreach(t ${all})
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
    target_compile_options(${t} PRIVATE /W4)
    # user32 is needed only to start Reporter, so it is loaded only then.
    target_link_libraries(${t} PRIVATE ws2_32 user32 delayimp)
    target_link_options(${t} PRIVATE /DELAYLOAD:user32.dll)
  endforeach()
endif()

if(WIN32)
  add_executable(m0-outside outside_windows.cpp ${platform})
  target_compile_definitions(m0-outside PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
  target_link_libraries(m0-outside PRIVATE ws2_32 user32 kernel32)
endif()
