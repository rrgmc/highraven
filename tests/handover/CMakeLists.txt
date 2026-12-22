# The real hook against Reporter's receiving side.
highraven_add_program(handover_recorder
    SOURCES handover_recorder.cpp
    LIBRARIES highraven_reporter_core)
foreach(test tst_hookprocess tst_nothinglost)
    highraven_add_test(${test}
        SOURCES ${test}.cpp HookCopy.cpp HookCopy.h
        LIBRARIES highraven_test_support highraven_reporter_core)
    add_dependencies(${test} handover_recorder)
endforeach()
# Measures the hand-over. Run by hand, on a quiet machine: `task bench-hook`.
highraven_add_program(hook_bench
    SOURCES hook_bench.cpp HookCopy.cpp HookCopy.h
    LIBRARIES highraven_test_support highraven_reporter_core highraven_hook_core_for_tests)
