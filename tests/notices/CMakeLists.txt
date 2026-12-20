# Over real collectors, with a fake in the place of the system that shows notifications.
foreach(test tst_noticeclaims tst_shownnotices)
    highraven_add_test(${test}
        SOURCES ${test}.cpp FakeNotifier.h ../reporter/FakeCollector.h
        LIBRARIES highraven_notices highraven_collector_core highraven_secure_test_support)
endforeach()
