# Throwaway program for M14 (docs/milestones.md): an app that starts the headless collector.
cmake_minimum_required(VERSION 3.21)
project(highraven_m14_launcher CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)
add_executable(m14-launcher WIN32 MACOSX_BUNDLE main.cpp)
target_link_libraries(m14-launcher PRIVATE Qt6::Widgets)
if(APPLE)
  # VERSION: build again with another one for the check after an upgrade.
  set(VERSION 1 CACHE STRING "The bundle's version")
  # IDENTITY is a signing identity, or - for ad hoc.
  set(IDENTITY - CACHE STRING "")
  # COLLECTOR: highraven-collector of the main build, copied into the bundle as the one app will
  # have it. Empty: give --collector at the start.
  set(COLLECTOR "" CACHE FILEPATH "")
  set_target_properties(m14-launcher PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER dev.highraven.m14launcher
    MACOSX_BUNDLE_BUNDLE_NAME "High Raven M14" MACOSX_BUNDLE_BUNDLE_VERSION ${VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING 0.${VERSION})
  add_custom_command(TARGET m14-launcher POST_BUILD
    COMMAND plutil -replace NSLocalNetworkUsageDescription -string
            "High Raven M14 checks the question about the local network."
            "$<TARGET_BUNDLE_CONTENT_DIR:m14-launcher>/Info.plist")
  if(COLLECTOR)
    add_custom_command(TARGET m14-launcher POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy "${COLLECTOR}" "$<TARGET_BUNDLE_CONTENT_DIR:m14-launcher>/MacOS/highraven-collector")
  endif()
  add_custom_command(TARGET m14-launcher POST_BUILD
    COMMAND codesign --force --deep --sign "${IDENTITY}" "$<TARGET_BUNDLE_DIR:m14-launcher>")
endif()
