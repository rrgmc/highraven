# What Watcher, the collector and the UI say to each other (docs/protocol.md). Qt Core only.
highraven_add_library(highraven_protocol
    Account.cpp Account.h
    Activity.cpp Activity.h
    Attention.cpp Attention.h
    BranchPush.cpp BranchPush.h
    Capabilities.cpp Capabilities.h
    Category.cpp Category.h
    CollectorSettings.cpp CollectorSettings.h
    Event.cpp Event.h
    EventStreamParser.cpp EventStreamParser.h
    Failure.cpp Failure.h
    Forge.cpp Forge.h
    ForgeToken.cpp ForgeToken.h
    ForgeTrouble.cpp ForgeTrouble.h
    Hours.cpp Hours.h
    Json.cpp Json.h
    Machine.cpp Machine.h
    MachineLoad.cpp MachineLoad.h
    Names.h
    Notice.cpp Notice.h
    NoticeMatter.cpp NoticeMatter.h
    NoticeRules.cpp NoticeRules.h
    NoticeText.cpp NoticeText.h
    NtfyAddress.cpp NtfyAddress.h
    OpenLinks.cpp OpenLinks.h
    PillLook.cpp PillLook.h
    Progress.cpp Progress.h
    ProtocolVersion.cpp ProtocolVersion.h
    PullRequestUrl.cpp PullRequestUrl.h
    Rules.cpp Rules.h
    Session.cpp Session.h
    SessionFilter.cpp SessionFilter.h
    SessionMark.cpp SessionMark.h
    SessionState.cpp SessionState.h
    SessionStatus.cpp SessionStatus.h
    WorkStatus.cpp WorkStatus.h
    TagLink.cpp TagLink.h
    Task.cpp Task.h
    Text.cpp Text.h
    Time.cpp Time.h
    Usage.cpp Usage.h)
target_link_libraries(highraven_protocol PUBLIC Qt6::Core)
