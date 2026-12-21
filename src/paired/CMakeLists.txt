# The collectors that this computer is paired with (docs/design.md, "Several collectors"): their
# shared list, pairing with one more, finding each again by its key, and which one to follow. For
# Reporter and the UI. Never Qt Gui or Widgets.
highraven_add_library(highraven_paired
    CollectorLink.cpp CollectorLink.h
    CollectorMover.cpp CollectorMover.h
    CollectorPairer.cpp CollectorPairer.h
    CollectorRanking.cpp CollectorRanking.h
    CollectorSearch.cpp CollectorSearch.h
    CollectorWatch.cpp CollectorWatch.h
    HostPort.cpp HostPort.h
    OwnPairer.cpp OwnPairer.h
    PairedList.cpp PairedList.h
    PrimaryRequest.cpp PrimaryRequest.h
    SecondaryRequest.cpp SecondaryRequest.h
    Successors.cpp Successors.h)
target_link_libraries(highraven_paired PUBLIC
    highraven_discovery highraven_platform_core highraven_protocol highraven_secure
    Qt6::Core Qt6::Network)
