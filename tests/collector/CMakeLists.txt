# Many functions that start whole collectors: together they take about 20 s on a quiet computer, and
# several times that on a busy runner.
highraven_add_test(tst_collector COST 10 PARTS 2 LABELS slow
    SOURCES tst_collector.cpp Events.h
    LIBRARIES highraven_collector_core highraven_fake_forges highraven_secure_test_support
        highraven_test_support)
highraven_add_test(tst_serviceinstall COST 6 LABELS slow
    SOURCES tst_serviceinstall.cpp
    LIBRARIES highraven_collector_core highraven_secure_test_support highraven_test_support)
highraven_add_test(tst_staterules
    SOURCES tst_staterules.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_sessiontimeline
    SOURCES tst_sessiontimeline.cpp Events.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_steptimes
    SOURCES tst_steptimes.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_store
    SOURCES tst_store.cpp Events.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_board
    SOURCES tst_board.cpp Events.h FakeForges.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_oldsessions
    SOURCES tst_oldsessions.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_accountusage
    SOURCES tst_accountusage.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_machineloads
    SOURCES tst_machineloads.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_marks
    SOURCES tst_marks.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_aside
    SOURCES tst_aside.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_seen
    SOURCES tst_seen.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_titles
    SOURCES tst_titles.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_seenmarks
    SOURCES tst_seenmarks.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_attention
    SOURCES tst_attention.cpp Events.h ForgeRig.h TestBoard.h
    LIBRARIES highraven_collector_core highraven_fake_forges)
highraven_add_test(tst_attentionmarks
    SOURCES tst_attentionmarks.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_priority
    SOURCES tst_priority.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_ongoing
    SOURCES tst_ongoing.cpp Events.h ForgeRig.h TestBoard.h
    LIBRARIES highraven_collector_core highraven_fake_forges)
highraven_add_test(tst_notices
    SOURCES tst_notices.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_claimdesk
    SOURCES tst_claimdesk.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_phonedesk
    SOURCES tst_phonedesk.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_ntfy
    SOURCES tst_ntfy.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_api LABELS slow
    SOURCES tst_api.cpp Events.h FakeForges.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_stepdown LABELS slow
    SOURCES tst_stepdown.cpp TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_replacedprimary LABELS slow
    SOURCES tst_replacedprimary.cpp TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support highraven_test_support)
highraven_add_test(tst_livestream LABELS slow
    SOURCES tst_livestream.cpp Events.h FakeForges.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_replay
    SOURCES tst_replay.cpp Events.h TestBoard.h
    LIBRARIES highraven_collector_core)
# Not QFINDTESTDATA: it needs the full path of the source file, which ccache makes a relative one.
target_compile_definitions(tst_replay PRIVATE
    HIGHRAVEN_REPLAY_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
highraven_add_test(tst_requestguard
    SOURCES tst_requestguard.cpp
    LIBRARIES highraven_collector_core)
highraven_add_test(tst_machines LABELS slow
    SOURCES tst_machines.cpp Events.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_httplimits
    SOURCES tst_httplimits.cpp Events.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support highraven_virtual_time)
highraven_add_test(tst_forgepoller LABELS slow
    SOURCES tst_forgepoller.cpp Events.h ForgeRig.h TestBoard.h
    LIBRARIES highraven_collector_core highraven_fake_forges)
highraven_add_test(tst_forgenews
    SOURCES tst_forgenews.cpp Events.h ForgeRig.h TestBoard.h
    LIBRARIES highraven_collector_core highraven_fake_forges)
highraven_add_test(tst_statusnews
    SOURCES tst_statusnews.cpp Events.h ForgeRig.h TestBoard.h
    LIBRARIES highraven_collector_core highraven_fake_forges)
highraven_add_test(tst_settingscopy LABELS slow
    SOURCES tst_settingscopy.cpp Events.h FakeForges.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support)
highraven_add_test(tst_primarycopy LABELS slow
    SOURCES tst_primarycopy.cpp Events.h FakeForges.h TestBoard.h TestServer.h
    LIBRARIES highraven_collector_core highraven_secure_test_support highraven_test_support)
