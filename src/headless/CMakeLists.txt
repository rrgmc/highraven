#highraven - collector : both parts of the collector, without an icon.Never Qt Gui or Widgets.
highraven_add_library(
    highraven_headless CollectorParts.cpp CollectorParts.h CollectorProgram.cpp CollectorProgram.h)
    target_link_libraries(highraven_headless PUBLIC highraven_collector_core
                              highraven_collector_starter highraven_watcher_core)
