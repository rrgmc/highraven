foreach(test tst_terminal tst_terminaltab)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_platform_terminal)
endforeach()
