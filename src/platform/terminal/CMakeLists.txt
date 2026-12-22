# The terminal that a session runs in. Qt Core only: a headless command shows it.
highraven_add_library(highraven_platform_terminal
    Terminal.h
    TerminalTab.cpp TerminalTab.h)
target_link_libraries(highraven_platform_terminal PUBLIC highraven_platform_core Qt6::Core)

if(WIN32)
    target_sources(highraven_platform_terminal PRIVATE Terminal_windows.cpp)
    target_link_libraries(highraven_platform_terminal PRIVATE Ole32 OleAut32 User32)
else()
    target_sources(highraven_platform_terminal PRIVATE Terminal_other.cpp)
endif()
