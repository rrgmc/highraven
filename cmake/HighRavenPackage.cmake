# What `cmake --install` puts on a computer, and the setup that `cpack -C Release` makes of it on
# Windows. On macOS packaging/macos/package.sh makes the installer, and on Linux
# packaging/linux/make-archives.sh the archives (docs/install.md).

set(CPACK_PACKAGE_NAME highraven)
set(CPACK_PACKAGE_VENDOR "Rangel Reale")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A dashboard of AI coding sessions across several computers")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_VERBATIM_VARIABLES ON)

if(WIN32)
    include(HighRavenPackage_windows)
elseif(APPLE)
    include(HighRavenPackage_mac)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(HighRavenPackage_linux)
endif()
