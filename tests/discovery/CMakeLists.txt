foreach(test tst_discoveryrules tst_discovery)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_discovery)
endforeach()
