# None of these links more of High Raven than the library, and what the tests share.

# The layout, copied with its tests.
foreach(test tst_headerpill tst_layoutedits tst_layoutjson tst_normalize tst_presets)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_dashboard)
endforeach()

highraven_add_test(tst_layoutview
    SOURCES tst_layoutview.cpp
    LIBRARIES highraven_dashboard highraven_gui_virtual_time)

foreach(test tst_dashboardpage tst_dashboardstore tst_dropoverlay tst_layouteditor tst_panelregistry)
    highraven_add_test(${test} SOURCES ${test}.cpp FakePanels.h LIBRARIES highraven_dashboard)
endforeach()

# The style of the apps, with the tabs of the dashboards.
highraven_add_test(tst_appstyle SOURCES tst_appstyle.cpp LIBRARIES highraven_dashboard)

# The app in examples/dashboard, which uses the library as another app would.
highraven_add_test(tst_dashboardexample
    SOURCES tst_dashboardexample.cpp
    LIBRARIES highraven_dashboard_example_parts)
