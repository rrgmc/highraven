foreach(test tst_antigravityadapter tst_antigravitytranscript tst_approvaltext
        tst_claudeadapter tst_claudehooks tst_claudemod tst_codexadapter tst_codextranscript tst_formats
        tst_hooklistener tst_intake tst_progresstext tst_pullrequests tst_pushedtags tst_watcher tst_watcherconfig
        tst_repositories tst_sendqueue tst_sessioncache tst_sessionprocess
        tst_sessionqueues tst_sessiontext tst_tasklist tst_throttle tst_transcript
        tst_usageanswers)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_watcher_core)
endforeach()
if(HIGHRAVEN_SANITIZE) # many times slower, so it gets shorter texts
    target_compile_definitions(tst_sessiontext PRIVATE HIGHRAVEN_SANITIZED)
endif()
# The summaries, with a program in the place of claude.
highraven_add_program(fake_claude SOURCES fake_claude.cpp LIBRARIES Qt6::Core)
highraven_add_test(tst_summaries COST 30 LABELS slow
    SOURCES tst_summaries.cpp
    LIBRARIES highraven_watcher_core)
add_dependencies(tst_summaries fake_claude)
highraven_add_test(tst_accountids LABELS slow SOURCES tst_accountids.cpp LIBRARIES highraven_watcher_core)
add_dependencies(tst_accountids fake_claude)
highraven_add_test(tst_answeredapprovals LABELS slow
    SOURCES tst_answeredapprovals.cpp
    LIBRARIES highraven_watcher_core highraven_collector_core)
add_dependencies(tst_answeredapprovals fake_claude)
# Through to what the collector makes of it.
foreach(test tst_antigravitysessions tst_claudesessions tst_codexsessions tst_liveness)
    highraven_add_test(${test}
        SOURCES ${test}.cpp
        LIBRARIES highraven_watcher_core highraven_collector_core)
endforeach()
# Codex's hooks, with a program in the place of codex.
highraven_add_program(fake_codex SOURCES fake_codex.cpp LIBRARIES Qt6::Core)
highraven_add_test(tst_codexhooks LABELS slow
    SOURCES tst_codexhooks.cpp
    LIBRARIES highraven_watcher_core highraven_test_support)
add_dependencies(tst_codexhooks fake_codex)
# The same program, for what the shell makes of a command.
highraven_add_test(tst_antigravityhooks LABELS slow
    SOURCES tst_antigravityhooks.cpp
    LIBRARIES highraven_watcher_core)
add_dependencies(tst_antigravityhooks fake_codex)
highraven_add_test(tst_antigravitystatusline
    SOURCES tst_antigravitystatusline.cpp
    LIBRARIES highraven_watcher_core)
highraven_add_test(tst_collectorsender
    SOURCES tst_collectorsender.cpp FakeCollector.h
    LIBRARIES highraven_watcher_core highraven_secure_test_support)
# What is selected in the desktop app, with a time that the test moves.
highraven_add_test(tst_selectedsessions
    SOURCES tst_selectedsessions.cpp FakeCollector.h
    LIBRARIES highraven_watcher_core highraven_secure_test_support highraven_virtual_time)
# The account's usage, with programs in the place of claude, codex and agy.
highraven_add_test(tst_usagewatch LABELS slow
    SOURCES tst_usagewatch.cpp
    LIBRARIES highraven_watcher_core highraven_test_support highraven_virtual_time)
add_dependencies(tst_usagewatch fake_claude fake_codex)
# How busy this computer is, with a time that the test moves.
highraven_add_test(tst_loadwatch
    SOURCES tst_loadwatch.cpp FakeCollector.h
    LIBRARIES highraven_watcher_core highraven_secure_test_support highraven_virtual_time)
highraven_add_test(tst_usagesender
    SOURCES tst_usagesender.cpp FakeCollector.h
    LIBRARIES highraven_watcher_core highraven_secure_test_support)
