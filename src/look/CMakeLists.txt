# How the apps look: their style, the general widgets and the icons of a dashboard. It knows nothing of
# High Raven and links only Qt, so that the dashboards do not come to depend on sessions
# (docs/milestones.md, "M28 The dashboard as a library").
highraven_add_library(highraven_look
    MacLook.h)
target_link_libraries(highraven_look PUBLIC Qt6::Widgets)

if(APPLE)
    target_sources(highraven_look PRIVATE MacLook_mac.cpp)
else()
    target_sources(highraven_look PRIVATE MacLook.cpp)
endif()
