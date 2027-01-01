# A small app over the library of the dashboards, to learn from. tests/CMakeLists.txt adds this
# folder, so it is built with the tests and never without them. Nothing installs it.

# All but the main, so that its test (tests/dashboard/tst_dashboardexample.cpp) can use it too.
highraven_add_library(highraven_dashboard_example_parts
    ExampleDashboards.cpp ExampleDashboards.h
    ExampleIcons.cpp ExampleIcons.h
    ExampleWindow.cpp ExampleWindow.h
    ListPanel.cpp ListPanel.h
    NotePanel.cpp NotePanel.h)
target_include_directories(highraven_dashboard_example_parts PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(highraven_dashboard_example_parts PUBLIC highraven_dashboard)

highraven_add_program(highraven_dashboard_example
    SOURCES main.cpp
    LIBRARIES highraven_dashboard_example_parts)
set_target_properties(highraven_dashboard_example PROPERTIES WIN32_EXECUTABLE ON) # no console
