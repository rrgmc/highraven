highraven_add_test(tst_collector
    SOURCES tst_collector.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_staterules
    SOURCES tst_staterules.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_sessiontimeline
    SOURCES tst_sessiontimeline.cpp Events.h
    LIBRARIES highraven_collector_core)
