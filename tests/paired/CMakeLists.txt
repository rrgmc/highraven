highraven_add_test(tst_collectorranking
    SOURCES tst_collectorranking.cpp
    LIBRARIES highraven_paired)
highraven_add_test(tst_pairedlist
    SOURCES tst_pairedlist.cpp
    LIBRARIES highraven_paired)
# Against real collectors, on loopback.
highraven_add_test(tst_collectorwatch COST 18 LABELS slow
    SOURCES tst_collectorwatch.cpp RunningCollector.h
    LIBRARIES highraven_paired highraven_collector_core highraven_secure_test_support
        highraven_test_support highraven_virtual_time)
highraven_add_test(tst_collectorpairer LABELS slow
    SOURCES tst_collectorpairer.cpp RunningCollector.h
    LIBRARIES highraven_paired highraven_collector_core highraven_secure_test_support
        highraven_test_support)
highraven_add_test(tst_collectormover LABELS slow
    SOURCES tst_collectormover.cpp RunningCollector.h
    LIBRARIES highraven_paired highraven_collector_core highraven_secure_test_support
        highraven_test_support)
