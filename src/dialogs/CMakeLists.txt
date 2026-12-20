# The dialogs about collectors and machines (docs/design.md, "Several collectors"): connecting to a
# collector, pairing a machine, the lists of both, and the collector's tokens. For the UI and for the menus of the
# trays, with what the settings windows of those are made of.
highraven_add_library(highraven_dialogs
    CollectorsDialog.cpp CollectorsDialog.h
    ConnectDialog.cpp ConnectDialog.h
    DialogParts.cpp DialogParts.h
    DurationField.cpp DurationField.h
    ForgeTokenDialog.cpp ForgeTokenDialog.h
    ForgeTokensDialog.cpp ForgeTokensDialog.h
    MachinesDialog.cpp MachinesDialog.h
    PagedDialog.cpp PagedDialog.h
    PairMachineDialog.cpp PairMachineDialog.h)
target_link_libraries(highraven_dialogs PUBLIC
    highraven_paired highraven_protocol highraven_secure Qt6::Widgets)
