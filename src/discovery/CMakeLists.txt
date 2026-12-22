# How Watcher and the UI find the collectors of their network (docs/collector.md, "Discovery").
highraven_add_library(highraven_discovery
    CollectorSeeker.cpp CollectorSeeker.h
    DiscoveryMessage.cpp DiscoveryMessage.h
    DiscoveryResponder.cpp DiscoveryResponder.h
    DiscoveryScope.cpp DiscoveryScope.h
    LocalNetworks.cpp LocalNetworks.h
    OwnAddresses.cpp OwnAddresses.h)
target_link_libraries(highraven_discovery PUBLIC highraven_secure Qt6::Network)
