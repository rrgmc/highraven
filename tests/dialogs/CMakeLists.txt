# Against real collectors, on loopback.
highraven_add_test(tst_collectordialogs COST 28 LABELS slow
    SOURCES tst_collectordialogs.cpp ../paired/RunningCollector.h
    LIBRARIES highraven_dialogs highraven_collector_core highraven_secure_test_support
        highraven_test_support)

highraven_add_test(tst_pageddialog SOURCES tst_pageddialog.cpp
    LIBRARIES highraven_dialogs highraven_test_support)

highraven_add_test(tst_choicebar SOURCES tst_choicebar.cpp
    LIBRARIES highraven_dialogs highraven_test_support)
