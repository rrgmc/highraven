highraven_add_test(tst_tray
    SOURCES tst_tray.cpp FakeTrayPlace.h
    LIBRARIES highraven_tray highraven_gui_virtual_time)
highraven_add_test(tst_sharedtray SOURCES tst_sharedtray.cpp FakeTrayPlace.h LIBRARIES highraven_tray)
# Many functions with the real programs: on macOS the whole takes up to 100 s on a quiet runner.
highraven_add_test(tst_programtrays LIMIT 300 PACE 10 COST 20 PARTS 3 PROCESSORS 2 LABELS slow
    SOURCES tst_programtrays.cpp FakeTrayPlace.h TestCollector.h TestOwnCollector.h
    LIBRARIES highraven_watcher_tray_core highraven_collector_core highraven_fake_forges
        highraven_test_support)
highraven_add_test(tst_agentsdialog LABELS slow
    SOURCES tst_agentsdialog.cpp
    LIBRARIES highraven_watcher_tray_core highraven_test_support)
add_dependencies(tst_agentsdialog highraven-hook fake_codex)
# The collector that the app starts, with the real programs. A stand-in for the app, to be killed.
highraven_add_program(collector_starter_app
    SOURCES collector_starter_app.cpp TestCollector.h
    LIBRARIES highraven_collector_starter highraven_test_limits)
highraven_add_test(tst_collectorstarter COST 10 PARTS 2 LABELS slow
    SOURCES tst_collectorstarter.cpp TestCollector.h
    LIBRARIES highraven_collector_starter highraven_test_support)
target_compile_definitions(tst_collectorstarter PRIVATE
    HIGHRAVEN_STARTER_APP="$<TARGET_FILE:collector_starter_app>")
add_dependencies(tst_collectorstarter collector_starter_app)
# The one app's collector: its role, and the real collector that it starts and stops.
highraven_add_test(tst_owncollector LABELS slow
    SOURCES tst_owncollector.cpp TestCollector.h TestOwnCollector.h
    LIBRARIES highraven_watcher_tray_core highraven_test_support)
