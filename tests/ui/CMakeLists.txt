# The layout, copied with its tests.
foreach(test tst_headerpill tst_layoutedits tst_layoutjson tst_normalize tst_presets)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_ui)
endforeach()

highraven_add_test(tst_layoutview
    SOURCES tst_layoutview.cpp
    LIBRARIES highraven_ui highraven_gui_virtual_time)

foreach(test tst_dashboardfiles tst_dashboardpage tst_dashboardstore tst_dropoverlay tst_layouteditor
        tst_listlayouts)
    highraven_add_test(${test} SOURCES ${test}.cpp FakePanels.h LIBRARIES highraven_ui)
endforeach()

# The window of the session layouts, whose preview has no collector.
highraven_add_test(tst_sessionlayoutsdialog
    SOURCES tst_sessionlayoutsdialog.cpp
    LIBRARIES highraven_ui)

# The cases of the branches in a row, which the phone apps share.
highraven_add_test(tst_branchcases
    SOURCES tst_branchcases.cpp
    LIBRARIES highraven_ui highraven_shared_cases)

# The cases of news that I have not seen, which they share too.
highraven_add_test(tst_unseencases
    SOURCES tst_unseencases.cpp
    LIBRARIES highraven_ui highraven_shared_cases)

# The registry, and the real panels of the hours over the real collector library.
highraven_add_test(tst_panels
    SOURCES tst_panels.cpp FakePanels.h LivePanels.h PanelTestHelpers.h RealPanels.h UrlSink.h
    LIBRARIES highraven_ui highraven_collector_core highraven_secure_test_support
        highraven_test_samples)

highraven_add_test(tst_plainnames SOURCES tst_plainnames.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_linktemplates SOURCES tst_linktemplates.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_openplan SOURCES tst_openplan.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_repositorypages SOURCES tst_repositorypages.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_appstyle SOURCES tst_appstyle.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_commandbutton SOURCES tst_commandbutton.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_groupcolors SOURCES tst_groupcolors.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_uisettings SOURCES tst_uisettings.cpp LIBRARIES highraven_ui)

highraven_add_test(tst_updatenotifier
    SOURCES tst_updatenotifier.cpp
    LIBRARIES highraven_ui highraven_gui_virtual_time)

highraven_add_test(tst_pilllooks COST 40 SOURCES tst_pilllooks.cpp LIBRARIES highraven_ui)

# What finds and reads the icons of a folder, copied with its tests.
foreach(test tst_androidicon tst_iconfinder)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_ui)
endforeach()

highraven_add_test(tst_noticepicture SOURCES tst_noticepicture.cpp LIBRARIES highraven_ui)
highraven_add_test(tst_noticecases
    SOURCES tst_noticecases.cpp
    LIBRARIES highraven_ui highraven_shared_cases)

highraven_add_test(tst_hiding
    SOURCES tst_hiding.cpp FakePanels.h RealPanels.h ../platform_gui/FakeHotkey.h ../tray/FakeTrayPlace.h
    LIBRARIES highraven_ui)

highraven_add_test(tst_windowcolor
    SOURCES tst_windowcolor.cpp RealPanels.h ../platform_gui/FakeHotkey.h ../tray/FakeTrayPlace.h
    LIBRARIES highraven_ui)

if(WIN32)
    highraven_add_test(tst_minimizing
        SOURCES tst_minimizing_windows.cpp FakePanels.h ../platform_gui/FakeHotkey.h
            ../tray/FakeTrayPlace.h
        LIBRARIES highraven_ui)
endif()

highraven_add_test(tst_collectormenu
    SOURCES tst_collectormenu.cpp RealPanels.h
    LIBRARIES highraven_ui)

highraven_add_test(tst_mainwindow
    SOURCES tst_mainwindow.cpp FakePanels.h
    LIBRARIES highraven_ui)

# The real panels, over the in-memory synchronous Board backend (no loopback HTTPS/TLS server).
# The first is slow with the thread sanitizer.
highraven_add_test(tst_manysessions COST 60 LABELS slow
    SOURCES tst_manysessions.cpp InMemoryPanels.h PanelTestHelpers.h UrlSink.h
    LIBRARIES highraven_ui highraven_collector_core highraven_test_samples)
foreach(test tst_detailspanel tst_filterfrom tst_nextsession tst_outerfilters tst_selectsession tst_sessionwindows)
    highraven_add_test(${test}
        SOURCES ${test}.cpp InMemoryPanels.h PanelTestHelpers.h UrlSink.h
        LIBRARIES highraven_ui highraven_collector_core highraven_test_samples)
endforeach()
highraven_add_test(tst_computerspanel
    SOURCES tst_computerspanel.cpp InMemoryPanels.h PanelTestHelpers.h UrlSink.h
    LIBRARIES highraven_ui highraven_collector_core highraven_test_samples
        highraven_gui_virtual_time)
highraven_add_test(tst_usagepanel
    SOURCES tst_usagepanel.cpp InMemoryPanels.h PanelTestHelpers.h UrlSink.h
    LIBRARIES highraven_ui highraven_collector_core highraven_test_samples
        highraven_gui_virtual_time)
if(HIGHRAVEN_SANITIZE) # many times slower, so its times say nothing
    target_compile_definitions(tst_manysessions PRIVATE HIGHRAVEN_SANITIZED)
endif()

# From the answer to a question to the notification that goes away.
highraven_add_test(tst_settlednotices LABELS slow
    SOURCES tst_settlednotices.cpp ../notices/FakeNotifier.h InMemoryPanels.h PanelTestHelpers.h
    LIBRARIES highraven_ui highraven_collector_core highraven_secure_test_support
        highraven_test_samples)

# One file for each topic of the session list. A test of something new gets its own.
foreach(test tst_applinks tst_attentionpanel tst_countspanel tst_dockcounts tst_paneldialogs
        tst_panelsettings
        tst_sessionchoices tst_sessionpanel tst_sessionrows tst_sessionsymbols)
    highraven_add_test(${test}
        SOURCES ${test}.cpp InMemorySessionPanelFixture.h InMemoryPanels.h PanelTestHelpers.h
            UrlSink.h
        LIBRARIES highraven_ui highraven_collector_core highraven_test_samples)
endforeach()

foreach(test tst_flash tst_listcolors tst_listcolumns tst_listtabs tst_noticebell tst_unseen)
    highraven_add_test(${test}
        SOURCES ${test}.cpp InMemorySessionPanelFixture.h InMemoryPanels.h PanelTestHelpers.h
            UrlSink.h
        LIBRARIES highraven_ui highraven_collector_core highraven_test_samples
            highraven_gui_virtual_time)
endforeach()

# Pictures of the windows, to look at: cmake --build ... --target highraven_pictures
highraven_add_program(highraven_pictures
    SOURCES pictures.cpp RealPanels.h
    LIBRARIES highraven_ui highraven_tray highraven_collector_core highraven_secure_test_support
            highraven_watcher_tray_core
            highraven_test_samples highraven_test_support)
add_dependencies(highraven_pictures fake_codex)
target_compile_definitions(highraven_pictures PRIVATE
    HIGHRAVEN_CHANGELOG="${PROJECT_SOURCE_DIR}/CHANGELOG.md")
set_target_properties(highraven_pictures PROPERTIES EXCLUDE_FROM_ALL TRUE)
