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
