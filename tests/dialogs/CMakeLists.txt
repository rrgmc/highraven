# Against real collectors, on loopback.
highraven_add_test(tst_collectordialogs COST 28
    SOURCES tst_collectordialogs.cpp ../paired/RunningCollector.h
    LIBRARIES highraven_dialogs highraven_collector_core highraven_secure_test_support
        highraven_test_support)

highraven_add_test(tst_plaintext SOURCES tst_plaintext.cpp LIBRARIES highraven_dialogs)
