# The real hook against Watcher's receiving side.
highraven_add_program(handover_recorder
    SOURCES handover_recorder.cpp
    LIBRARIES highraven_watcher_core)
foreach(test tst_hookprocess tst_nothinglost)
    highraven_add_test(${test} LABELS slow
        SOURCES ${test}.cpp HookCopy.cpp HookCopy.h
        LIBRARIES highraven_test_support highraven_watcher_core)
    add_dependencies(${test} handover_recorder)
endforeach()
set_tests_properties(tst_nothinglost PROPERTIES COST 30)
# Measures the hand-over. Run by hand, on a quiet machine: `task bench-hook`.
highraven_add_program(hook_bench
    SOURCES hook_bench.cpp HookCopy.cpp HookCopy.h
    LIBRARIES highraven_test_support highraven_watcher_core highraven_hook_core_for_tests)
