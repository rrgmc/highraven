# What Reporter, the collector and the UI say to each other (docs/protocol.md). Qt Core only.
highraven_add_library(highraven_protocol
    ProtocolVersion.cpp ProtocolVersion.h)
target_link_libraries(highraven_protocol PUBLIC Qt6::Core)
