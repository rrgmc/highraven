foreach(test tst_apppaths tst_autostart tst_childprocess tst_instancelock tst_privatefiles
        tst_processwatch tst_startoptions)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_platform_core)
endforeach()
