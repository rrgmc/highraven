# The real hook against Watcher's receiving side.
highraven_add_program(handover_recorder
    SOURCES handover_recorder.cpp
    LIBRARIES highraven_watcher_core)
foreach(test tst_hookprocess tst_nothinglost)
    highraven_add_test(${test}
        SOURCES ${test}.cpp HookCopy.cpp HookCopy.h
        LIBRARIES highraven_test_support highraven_watcher_core)
    add_dependencies(${test} handover_recorder)
endforeach()
# tst_nothinglost ends its waits before ctest's limit, so that it says what was missing.
get_test_property(tst_nothinglost TIMEOUT limit)
set_property(TEST tst_nothinglost APPEND PROPERTY ENVIRONMENT "HIGHRAVEN_TEST_LIMIT=${limit}")
# Measures the hand-over. Run by hand, on a quiet machine: `task bench-hook`.
highraven_add_program(hook_bench
    SOURCES hook_bench.cpp HookCopy.cpp HookCopy.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_hook_core_for_tests)
