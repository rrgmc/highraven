foreach(test tst_hooklistener tst_intake tst_pullrequests tst_reporter
        tst_repositories tst_text)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_reporter_core)
endforeach()
