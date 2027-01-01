# The version, for every part, the hook included: no Qt.
configure_file(Version.h.in ${CMAKE_BINARY_DIR}/generated/highraven/Version.h @ONLY)
add_library(highraven_version INTERFACE)
target_include_directories(highraven_version INTERFACE ${CMAKE_BINARY_DIR}/generated)

# From the bottom up: a library links only ones above it in this list.
add_subdirectory(hook)          # no Qt
add_subdirectory(protocol)      # Core
add_subdirectory(qrcode)        # Core
add_subdirectory(platform/core) # Core
add_subdirectory(secure)        # Core, Network
add_subdirectory(discovery)     # Core, Network
add_subdirectory(paired)        # Core, Network
add_subdirectory(platform/channel) # Core, Network
add_subdirectory(platform/notify)  # Core, and DBus on Linux
add_subdirectory(platform/terminal) # Core
add_subdirectory(notices)       # Core, Network
add_subdirectory(look)          # Widgets
add_subdirectory(dashboard)     # Widgets
add_subdirectory(platform/gui)  # Widgets
add_subdirectory(dialogs)       # Widgets
add_subdirectory(watcher)      # Core, Network
add_subdirectory(forge)         # Core, Network
add_subdirectory(collector)     # Core, Network, HttpServer, Sql
add_subdirectory(tray)          # Widgets
add_subdirectory(headless)      # Core, Network, HttpServer, Sql
add_subdirectory(ui/data)       # Core, Network
add_subdirectory(ui)            # Widgets, Network, Svg
if(HIGHRAVEN_WEB)
    add_subdirectory(web)       # WebEngineWidgets
endif()
