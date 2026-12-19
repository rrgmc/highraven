highraven_add_test(tst_programs
    SOURCES tst_programs.cpp
    LIBRARIES highraven_test_support highraven_platform_channel)
highraven_add_test(tst_uiandcollector
    SOURCES tst_uiandcollector.cpp
    LIBRARIES highraven_test_support highraven_platform_channel highraven_ui_data)
