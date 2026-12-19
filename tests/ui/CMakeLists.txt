# The layout, copied with its tests.
foreach(test tst_headerpill tst_layoutedits tst_layoutjson tst_layoutview tst_normalise tst_presets)
    highraven_add_test(${test} SOURCES ${test}.cpp LIBRARIES highraven_ui)
endforeach()

foreach(test tst_dashboardstore tst_panels)
    highraven_add_test(${test} SOURCES ${test}.cpp FakePanels.h LIBRARIES highraven_ui)
endforeach()

highraven_add_test(tst_mainwindow
    SOURCES tst_mainwindow.cpp
    LIBRARIES highraven_ui)
