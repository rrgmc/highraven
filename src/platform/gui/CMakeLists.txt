# What differs between the systems and is seen: the tray, notifications, windows. The headless
# programs never link it.
highraven_add_library(highraven_platform_gui
    GuiApplication.cpp GuiApplication.h)
target_link_libraries(highraven_platform_gui PUBLIC highraven_platform_core Qt6::Widgets)
