highraven_add_test(tst_programs LABELS slow
    SOURCES tst_programs.cpp
    LIBRARIES highraven_test_support highraven_platform_channel)
highraven_add_test(tst_uiandcollector LABELS slow
    SOURCES tst_uiandcollector.cpp
    LIBRARIES highraven_test_support highraven_platform_channel highraven_secure highraven_ui_data)
highraven_add_test(tst_watchercommands LABELS slow
    SOURCES tst_watchercommands.cpp
    LIBRARIES highraven_test_support highraven_watcher_core)
add_dependencies(tst_watchercommands fake_codex)
highraven_add_test(tst_scriptedday COST 25 LABELS slow
    SOURCES tst_scriptedday.cpp
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure Qt6::Sql)
highraven_add_test(tst_severalcollectors PACE 10 LABELS slow
    SOURCES tst_severalcollectors.cpp CollectorPrograms.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure Qt6::Sql)
# The slowest one, in seconds. A new build folder has no times yet, so ctest would start it among the
# last ones, and then wait for it alone.
set_tests_properties(tst_severalcollectors PROPERTIES COST 40)
highraven_add_test(tst_killedtest LABELS slow
    SOURCES tst_killedtest.cpp CollectorPrograms.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure Qt6::Sql)
# With a Watcher as the real program, which waits for a collector that is back by its own timers.
foreach(test tst_laptopaway tst_othersoff)
    highraven_add_test(${test} PACE 10 LABELS slow
        SOURCES ${test}.cpp SecondaryPrograms.h CollectorPrograms.h
        LIBRARIES highraven_test_support highraven_watcher_core highraven_secure Qt6::Sql)
    set_tests_properties(${test} PROPERTIES COST 15)
endforeach()

# The stand-in for an agent has its name, which Watcher knows it by, and so a folder of its own.
qt_add_executable(highraven_agent_for_tests agent.cpp)
target_link_libraries(highraven_agent_for_tests PRIVATE Qt6::Core)
highraven_compile_options(highraven_agent_for_tests)
set_target_properties(highraven_agent_for_tests PROPERTIES
    OUTPUT_NAME claude
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/agent)
highraven_add_test(tst_killedagents LABELS slow
    SOURCES tst_killedagents.cpp
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure)
target_compile_definitions(tst_killedagents PRIVATE
    HIGHRAVEN_AGENT="$<TARGET_FILE:highraven_agent_for_tests>")
add_dependencies(tst_killedagents highraven_agent_for_tests)
highraven_add_test(tst_movecomputer PACE 10 LABELS slow
    SOURCES tst_movecomputer.cpp SecondaryPrograms.h CollectorPrograms.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure
        highraven_collector_starter Qt6::Sql)
set_tests_properties(tst_movecomputer PROPERTIES COST 15)
highraven_add_test(tst_steppingdown PACE 10 LABELS slow
    SOURCES tst_steppingdown.cpp SecondaryPrograms.h CollectorPrograms.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_secure highraven_paired
        highraven_collector_starter Qt6::Sql)
set_tests_properties(tst_steppingdown PROPERTIES COST 15)
