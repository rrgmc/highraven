# The dialogs about collectors and machines (docs/design.md, "Several collectors"): connecting to a
# collector, pairing a machine, the lists of both, and the collector's categories and tokens. For the
# UI and for the menus of the trays, with what the settings windows of those are made of, and the style
# of both apps.
highraven_add_library(highraven_dialogs
    AppStyle.cpp AppStyle.h
    Card.cpp Card.h
    CategoriesDialog.cpp CategoriesDialog.h
    CategoryDialog.cpp CategoryDialog.h
    ChoiceBar.cpp ChoiceBar.h
    CollectorsDialog.cpp CollectorsDialog.h
    ColorChooser.cpp ColorChooser.h
    ColorDot.cpp ColorDot.h
    Colors.h
    ConnectDialog.cpp ConnectDialog.h
    CopyCategoriesDialog.cpp CopyCategoriesDialog.h
    DialogParts.cpp DialogParts.h
    DurationField.cpp DurationField.h
    ForgeTokenDialog.cpp ForgeTokenDialog.h
    ForgeTokensDialog.cpp ForgeTokensDialog.h
    FrameColor.cpp FrameColor.h
    MachinesDialog.cpp MachinesDialog.h
    PagedDialog.cpp PagedDialog.h
    PaintedIconEngine.h
    PairMachineDialog.cpp PairMachineDialog.h
    PlainText.cpp PlainText.h
    QrCodeLabel.cpp QrCodeLabel.h
    SettingsPage.cpp SettingsPage.h
    SwitchBox.cpp SwitchBox.h
    TabList.cpp TabList.h
    TabWheel.cpp TabWheel.h)
target_link_libraries(highraven_dialogs PUBLIC
    highraven_look highraven_paired highraven_platform_gui highraven_protocol highraven_qrcode
    highraven_secure Qt6::Widgets)
