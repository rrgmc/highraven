# Watcher (docs/watcher.md), shared by its tray and headless programs. Never Qt Gui or Widgets.
highraven_add_library(highraven_watcher_core
    AccountIds.cpp AccountIds.h
    Agent.cpp Agent.h
    AgentEvent.cpp AgentEvent.h
    AgentFile.cpp AgentFile.h
    AgentFolders.cpp AgentFolders.h
    AgentHooks.cpp AgentHooks.h
    AgentProgram.cpp AgentProgram.h
    AgentSetup.cpp AgentSetup.h
    AgentUsage.h
    AntigravityAdapter.cpp AntigravityAdapter.h
    AntigravityHooks.cpp AntigravityHooks.h
    AntigravityStatusLine.cpp AntigravityStatusLine.h
    AntigravityTools.cpp AntigravityTools.h
    AntigravityTranscript.cpp AntigravityTranscript.h
    AntigravityUsage.cpp AntigravityUsage.h
    Aside.cpp Aside.h
    AnsweredApprovals.cpp AnsweredApprovals.h
    ApprovalText.cpp ApprovalText.h
    ArchivedSessions.cpp ArchivedSessions.h
    BrokenTurns.cpp BrokenTurns.h
    CiWaits.cpp CiWaits.h
    ClaudeAdapter.cpp ClaudeAdapter.h
    ClaudeDesktop.cpp ClaudeDesktop.h
    ClaudeHooks.cpp ClaudeHooks.h
    ClaudeMod.cpp ClaudeMod.h
    ClaudeProgram.cpp ClaudeProgram.h
    ClaudeTools.cpp ClaudeTools.h
    ClaudeTranscript.cpp ClaudeTranscript.h
    ClaudeUsage.cpp ClaudeUsage.h
    CodexAdapter.cpp CodexAdapter.h
    CodexHooks.cpp CodexHooks.h
    CodexServer.cpp CodexServer.h
    CodexTools.cpp CodexTools.h
    CodexTranscript.cpp CodexTranscript.h
    CodexUsage.cpp CodexUsage.h
    CollectorCommands.cpp CollectorCommands.h
    CollectorSender.cpp CollectorSender.h
    Commands.cpp Commands.h
    Endpoint.cpp Endpoint.h
    EventSink.h
    FormatCheck.cpp FormatCheck.h
    FormatWatch.cpp FormatWatch.h
    GitRepository.cpp GitRepository.h
    HandOver.cpp HandOver.h
    HandledIds.cpp HandledIds.h
    HookListener.cpp HookListener.h
    Intake.cpp Intake.h
    JsonText.cpp JsonText.h
    Liveness.cpp Liveness.h
    LoadWatch.cpp LoadWatch.h
    Log.cpp Log.h
    NewestSender.cpp NewestSender.h
    Outbox.cpp Outbox.h
    OutsideFiles.cpp OutsideFiles.h
    ProgressText.cpp ProgressText.h
    Projects.cpp Projects.h
    PullRequests.cpp PullRequests.h
    PushedTags.cpp PushedTags.h
    Questions.cpp Questions.h
    Watcher.cpp Watcher.h
    WatcherConfig.cpp WatcherConfig.h
    WatcherStart.cpp WatcherStart.h
    SelectedSessions.cpp SelectedSessions.h
    SendQueue.cpp SendQueue.h
    SessionCache.cpp SessionCache.h
    SessionCommand.cpp SessionCommand.h
    SessionProcess.cpp SessionProcess.h
    SessionQueues.cpp SessionQueues.h
    ShellCommand.cpp ShellCommand.h
    Skill.cpp Skill.h
    Spool.cpp Spool.h
    Summaries.cpp Summaries.h
    TaskList.cpp TaskList.h
    Text.cpp Text.h
    Throttle.cpp Throttle.h
    ToolCall.cpp ToolCall.h
    ToolPaths.cpp ToolPaths.h
    TrackingPause.cpp TrackingPause.h
    Transcript.cpp Transcript.h
    UsageSender.cpp UsageSender.h
    UsageWatch.cpp UsageWatch.h)
if(WIN32)
    target_sources(highraven_watcher_core PRIVATE
        AgentProgram_windows.cpp AntigravityHooks_windows.cpp ClaudeDesktop_windows.cpp
        ClaudeProgram_windows.cpp CodexHooks_windows.cpp OutsideFiles_windows.cpp ToolPaths_windows.cpp)
    target_link_libraries(highraven_watcher_core PRIVATE Mpr)
else()
    target_sources(highraven_watcher_core PRIVATE
        AgentProgram_posix.cpp AntigravityHooks_posix.cpp ClaudeProgram_posix.cpp
        CodexHooks_posix.cpp OutsideFiles_posix.cpp PosixCommand.cpp PosixCommand.h ToolPaths_posix.cpp)
    if(APPLE)
        target_sources(highraven_watcher_core PRIVATE ClaudeDesktop_mac.cpp)
    else()
        target_sources(highraven_watcher_core PRIVATE ClaudeDesktop_linux.cpp)
    endif()
endif()
target_link_libraries(highraven_watcher_core PUBLIC
    highraven_paired highraven_platform_channel highraven_platform_core highraven_platform_terminal
    highraven_protocol
    Qt6::Core Qt6::Network)
