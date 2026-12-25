# The limits of the waits of every test (TestLimits.h). highraven_add_test links it to each.
# With it the guard that ends what a test started (TestGuard.h).
highraven_add_library(highraven_test_limits TestLimits.cpp TestLimits.h TestGuard.cpp TestGuard.h)
target_include_directories(highraven_test_limits PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_test_limits PUBLIC Qt6::Core PRIVATE Qt6::Test)
if(WIN32)
    target_sources(highraven_test_limits PRIVATE TestLimits_windows.cpp TestGuard_windows.cpp)
else()
    target_sources(highraven_test_limits PRIVATE TestLimits_posix.cpp TestGuard_posix.cpp)
    add_executable(highraven_test_guard GuardProgram_posix.cpp GuardMark.h
        $<IF:$<BOOL:${APPLE}>,GuardMark_mac.cpp,GuardMark_linux.cpp>)
    target_include_directories(highraven_test_guard PRIVATE ${PROJECT_SOURCE_DIR}/tests)
    highraven_compile_options(highraven_test_guard)
    target_compile_definitions(highraven_test_limits PRIVATE
        HIGHRAVEN_TEST_GUARD="$<TARGET_FILE:highraven_test_guard>")
    add_dependencies(highraven_test_limits highraven_test_guard)
endif()

# Time that a test moves itself (VirtualTime.h).
highraven_add_library(highraven_virtual_time TestClock.h VirtualTime.cpp VirtualTime.h)
target_include_directories(highraven_virtual_time PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_virtual_time PUBLIC highraven_platform_core Qt6::Core
    PRIVATE Qt6::CorePrivate)
if(WIN32)
    target_sources(highraven_virtual_time PRIVATE VirtualTime_windows.cpp)
else()
    target_sources(highraven_virtual_time PRIVATE VirtualTime_posix.cpp)
endif()

# GUI hook for VirtualTime (installForGui), kept separate so headless targets never link Qt6::Gui.
highraven_add_library(highraven_gui_virtual_time VirtualTime_gui.cpp)
target_link_libraries(highraven_gui_virtual_time
    PUBLIC highraven_virtual_time
    PRIVATE Qt6::Gui Qt6::GuiPrivate)

# The cases that the phone apps run too, read from tests/cases at each run.
highraven_add_library(highraven_shared_cases SharedCases.cpp SharedCases.h)
target_include_directories(highraven_shared_cases PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_compile_definitions(highraven_shared_cases PRIVATE
    HIGHRAVEN_SHARED_CASES="${PROJECT_SOURCE_DIR}/tests/cases")
target_link_libraries(highraven_shared_cases PUBLIC Qt6::Core Qt6::Test)

# Helpers for the tests that start our programs.
highraven_add_library(highraven_test_support Program.cpp Program.h TestFolder.cpp TestFolder.h)
target_include_directories(highraven_test_support PUBLIC ${PROJECT_SOURCE_DIR}/tests)
target_link_libraries(highraven_test_support PUBLIC Qt6::Core highraven_test_limits PRIVATE
    highraven_platform_core Qt6::Network)
if(WIN32)
    target_sources(highraven_test_support PRIVATE Program_windows.cpp)
else()
    target_sources(highraven_test_support PRIVATE Program_posix.cpp)
endif()
foreach(program highraven highraven-collector-tray
        highraven-collector highraven-hook)
    string(APPEND programs "{\"${program}\", \"$<TARGET_FILE:${program}>\"},\n")
    add_dependencies(highraven_test_support ${program})
endforeach()
# Where the programs are: macOS puts some in bundles.
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/ProgramFiles.inc CONTENT "${programs}")
target_include_directories(highraven_test_support PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>)

highraven_add_test(tst_virtualtime
    SOURCES tst_virtualtime.cpp
    LIBRARIES highraven_virtual_time Qt6::Network)

highraven_add_test(tst_guivirtualtime
    SOURCES tst_guivirtualtime.cpp
    LIBRARIES highraven_gui_virtual_time highraven_ui_data Qt6::Widgets)
