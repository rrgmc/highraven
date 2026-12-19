highraven_add_test(tst_tray SOURCES tst_tray.cpp FakeTrayPlace.h LIBRARIES highraven_tray)
highraven_add_test(tst_programtrays
    SOURCES tst_programtrays.cpp FakeTrayPlace.h
    LIBRARIES highraven_reporter_tray_core highraven_collector_tray_core highraven_test_support)
highraven_add_test(tst_claudedialog
    SOURCES tst_claudedialog.cpp
    LIBRARIES highraven_reporter_tray_core highraven_test_support)
add_dependencies(tst_claudedialog highraven-hook)
