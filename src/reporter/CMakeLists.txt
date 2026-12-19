# Reporter (docs/reporter.md), shared by its tray and headless programs. Never Qt Gui or Widgets.
highraven_add_library(highraven_reporter_core
    AgentEvent.cpp AgentEvent.h
    CiWaits.cpp CiWaits.h
    ClaudeAdapter.cpp ClaudeAdapter.h
    ClaudeHooks.cpp ClaudeHooks.h
    Endpoint.cpp Endpoint.h
    GitRepository.cpp GitRepository.h
    HandOver.cpp HandOver.h
    HandledIds.cpp HandledIds.h
    HookListener.cpp HookListener.h
    Intake.cpp Intake.h
    JsonText.cpp JsonText.h
    Log.cpp Log.h
    Projects.cpp Projects.h
    PullRequests.cpp PullRequests.h
    Questions.cpp Questions.h
    Reporter.cpp Reporter.h
    ReporterConfig.cpp ReporterConfig.h
    SessionCache.cpp SessionCache.h
    SessionCommand.cpp SessionCommand.h
    ShellCommand.cpp ShellCommand.h
    Spool.cpp Spool.h
    Text.cpp Text.h
    Throttle.cpp Throttle.h
    ToolCall.cpp ToolCall.h
    ToolPaths.cpp ToolPaths.h
    Transcript.cpp Transcript.h)
if(WIN32)
    target_sources(highraven_reporter_core PRIVATE ToolPaths_windows.cpp)
else()
    target_sources(highraven_reporter_core PRIVATE ToolPaths_posix.cpp)
endif()
target_link_libraries(highraven_reporter_core PUBLIC
    highraven_platform_core highraven_protocol Qt6::Core Qt6::Network)
