# Reporter (docs/reporter.md), shared by its tray and headless programs. Never Qt Gui or Widgets.
highraven_add_library(highraven_reporter_core
    Endpoint.cpp Endpoint.h
    HandOver.cpp HandOver.h
    HandledIds.cpp HandledIds.h
    HookListener.cpp HookListener.h
    Intake.cpp Intake.h
    Log.cpp Log.h
    Reporter.cpp Reporter.h
    Spool.cpp Spool.h)
target_link_libraries(highraven_reporter_core PUBLIC
    highraven_platform_core highraven_protocol Qt6::Core Qt6::Network)
