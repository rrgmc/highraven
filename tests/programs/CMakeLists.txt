highraven_add_test(tst_programs
    SOURCES tst_programs.cpp
    LIBRARIES highraven_test_support highraven_platform_channel)
highraven_add_test(tst_uiandcollector
    SOURCES tst_uiandcollector.cpp
    LIBRARIES highraven_test_support highraven_platform_channel highraven_secure highraven_ui_data)
highraven_add_test(tst_reportercommands
    SOURCES tst_reportercommands.cpp
    LIBRARIES highraven_test_support highraven_reporter_core)
highraven_add_test(tst_scriptedday
    SOURCES tst_scriptedday.cpp
    LIBRARIES highraven_test_support highraven_reporter_core highraven_secure Qt6::Sql)
highraven_add_test(tst_severalcollectors
    SOURCES tst_severalcollectors.cpp
    LIBRARIES highraven_test_support highraven_reporter_core highraven_secure Qt6::Sql)

# The stand-in for an agent has its name, which Reporter knows it by, and so a folder of its own.
qt_add_executable(highraven_agent_for_tests agent.cpp)
target_link_libraries(highraven_agent_for_tests PRIVATE Qt6::Core)
highraven_compile_options(highraven_agent_for_tests)
set_target_properties(highraven_agent_for_tests PROPERTIES
    OUTPUT_NAME claude
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/agent)
highraven_add_test(tst_killedagents
    SOURCES tst_killedagents.cpp
    LIBRARIES highraven_test_support highraven_reporter_core highraven_secure)
target_compile_definitions(tst_killedagents PRIVATE
    HIGHRAVEN_AGENT="$<TARGET_FILE:highraven_agent_for_tests>")
add_dependencies(tst_killedagents highraven_agent_for_tests)
