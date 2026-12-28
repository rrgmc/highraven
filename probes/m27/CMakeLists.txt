# Throwaway program for M27 (docs/milestones.md): a list that opens under an icon in the menu bar of macOS.
cmake_minimum_required(VERSION 3.21)
project(highraven_m27 CXX OBJCXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
add_compile_options(-fobjc-arc)
add_executable(m27-popup MACOSX_BUNDLE main.mm)
target_link_libraries(m27-popup PRIVATE Qt6::Widgets Qt6::Network "-framework AppKit")
set_target_properties(m27-popup PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER dev.highraven.m27popup
  MACOSX_BUNDLE_BUNDLE_NAME "High Raven M27")
add_custom_command(TARGET m27-popup POST_BUILD
  COMMAND codesign --force --sign - "$<TARGET_BUNDLE_DIR:m27-popup>")
