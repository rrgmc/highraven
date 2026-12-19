# The collector (docs/collector.md), shared by its tray and headless programs. Never Qt Gui or
# Widgets.
highraven_add_library(highraven_collector_core
    Board.cpp Board.h
    Collector.cpp Collector.h
    Migrations.cpp Migrations.h
    Rules.cpp Rules.h
    SessionTimeline.cpp SessionTimeline.h
    StateRules.cpp StateRules.h
    Store.cpp Store.h
    StoreError.h)
target_link_libraries(highraven_collector_core PUBLIC
    highraven_platform_core highraven_protocol Qt6::Core Qt6::HttpServer Qt6::Network Qt6::Sql)
