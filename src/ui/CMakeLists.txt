# The dashboards (docs/design.md, "The UI").
highraven_add_library(highraven_ui
    MainWindow.cpp MainWindow.h)
target_link_libraries(highraven_ui PUBLIC
    highraven_platform_gui highraven_protocol Qt6::Network Qt6::Svg Qt6::Widgets)
