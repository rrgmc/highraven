foreach(test tst_claudeadapter tst_claudehooks tst_hooklistener tst_intake tst_pullrequests tst_reporter
        tst_reporterconfig tst_repositories tst_sendqueue tst_sessioncache tst_sessionqueues
        tst_sessiontext tst_throttle tst_transcript)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_reporter_core)
endforeach()
# The summaries, with a program in the place of claude.
highraven_add_program(fake_claude SOURCES fake_claude.cpp LIBRARIES Qt6::Core)
highraven_add_test(tst_summaries SOURCES tst_summaries.cpp LIBRARIES highraven_reporter_core)
add_dependencies(tst_summaries fake_claude)
highraven_add_test(tst_collectorsender
    SOURCES tst_collectorsender.cpp FakeCollector.h
    LIBRARIES highraven_reporter_core highraven_secure_test_support)
highraven_add_test(tst_noticeclaims
    SOURCES tst_noticeclaims.cpp FakeCollector.h FakeNotifier.h
    LIBRARIES highraven_reporter_core highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_reporternotices
    SOURCES tst_reporternotices.cpp FakeCollector.h FakeNotifier.h
    LIBRARIES highraven_reporter_core highraven_collector_core highraven_secure_test_support)
