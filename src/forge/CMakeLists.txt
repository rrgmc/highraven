# Asks GitHub and GitLab about pull requests and their checks (docs/collector.md, "Pull requests and
# CI"), for the collector. It knows nothing of sessions.
highraven_add_library(highraven_forge
    CheckSummary.cpp CheckSummary.h
    ForgeCalls.cpp ForgeCalls.h
    ForgeClient.cpp ForgeClient.h
    ForgeConfig.cpp ForgeConfig.h
    ForgeHttp.cpp ForgeHttp.h
    ForgeItem.h
    GitHubClient.cpp
    GitLabClient.cpp
    HostGuard.cpp HostGuard.h
    RunTimes.cpp RunTimes.h)
target_link_libraries(highraven_forge PUBLIC highraven_protocol Qt6::Core Qt6::Network)
