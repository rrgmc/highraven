highraven_add_test(tst_tray SOURCES tst_tray.cpp FakeTrayPlace.h LIBRARIES highraven_tray)
highraven_add_test(tst_programtrays
    SOURCES tst_programtrays.cpp FakeTrayPlace.h
    LIBRARIES highraven_reporter_tray_core highraven_collector_tray_core highraven_test_support)
highraven_add_test(tst_agentsdialog
    SOURCES tst_agentsdialog.cpp
    LIBRARIES highraven_reporter_tray_core highraven_test_support)
add_dependencies(tst_agentsdialog highraven-hook fake_codex)
