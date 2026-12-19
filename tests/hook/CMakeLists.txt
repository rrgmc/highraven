foreach(test tst_hookancestors tst_hookfiles tst_hookjson tst_hookpaths)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_hook_core_for_tests highraven_platform_core)
endforeach()
