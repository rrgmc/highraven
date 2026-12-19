foreach(test tst_hooklistener tst_intake tst_reporter)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_reporter_core)
endforeach()
