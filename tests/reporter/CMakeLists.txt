foreach(test tst_claudeadapter tst_claudehooks tst_hooklistener tst_intake tst_pullrequests tst_reporter
        tst_reporterconfig
        tst_repositories tst_sessiontext tst_transcript)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_reporter_core)
endforeach()
