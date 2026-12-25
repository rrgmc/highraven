# Over real collectors, with a fake in the place of the system that shows notifications.
foreach(test tst_noticeclaims tst_shownnotices)
    highraven_add_test(${test} LABELS slow
        SOURCES ${test}.cpp FakeNotifier.h ../watcher/FakeCollector.h
        LIBRARIES highraven_notices highraven_collector_core highraven_secure_test_support)
endforeach()
highraven_add_test(tst_shownnotice
    SOURCES tst_shownnotice.cpp
    LIBRARIES highraven_notices)
