# How the apps look: their style, the general widgets and the icons of a dashboard. It knows nothing of
# High Raven and links only Qt, so that the dashboards do not come to depend on sessions
# (docs/milestones.md, "M28 The dashboard as a library").
highraven_add_library(highraven_look
    AppStyle.cpp AppStyle.h
    Card.cpp Card.h
    ColorChooser.cpp ColorChooser.h
    ColorDot.cpp ColorDot.h
    Colors.h
    FrameColor.cpp FrameColor.h
    LineIcons.cpp LineIcons.h
    MacLook.h
    MessageView.cpp MessageView.h
    PaintedIconEngine.h
    PlainText.cpp PlainText.h
    PopupFrame.cpp PopupFrame.h
    SwitchBox.cpp SwitchBox.h
    TabList.cpp TabList.h
    TabWheel.cpp TabWheel.h)
target_link_libraries(highraven_look PUBLIC Qt6::Widgets)

if(APPLE)
    target_sources(highraven_look PRIVATE MacLook_mac.cpp)
else()
    target_sources(highraven_look PRIVATE MacLook.cpp)
endif()
