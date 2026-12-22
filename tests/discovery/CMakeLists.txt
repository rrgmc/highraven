foreach(test tst_discoveryrules tst_discovery tst_ownaddresses)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_discovery)
endforeach()
