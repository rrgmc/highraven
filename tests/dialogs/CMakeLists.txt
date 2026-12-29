# Against real collectors, on loopback.
highraven_add_test(tst_collectordialogs COST 28 LABELS slow
    SOURCES tst_collectordialogs.cpp ../paired/RunningCollector.h
    LIBRARIES highraven_dialogs highraven_collector_core highraven_secure_test_support
        highraven_test_support)

highraven_add_test(tst_tablist SOURCES tst_tablist.cpp
    LIBRARIES highraven_dialogs highraven_test_support)

highraven_add_test(tst_pageddialog SOURCES tst_pageddialog.cpp
    LIBRARIES highraven_dialogs highraven_test_support)

highraven_add_test(tst_tabwheel SOURCES tst_tabwheel.cpp LIBRARIES highraven_dialogs)

highraven_add_test(tst_plaintext SOURCES tst_plaintext.cpp LIBRARIES highraven_dialogs)

highraven_add_test(tst_choicebar SOURCES tst_choicebar.cpp
    LIBRARIES highraven_dialogs highraven_test_support)
