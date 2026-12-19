# What `cmake --install` puts on a computer, and the installer that `cpack -C Release` makes of it in
# the build folder: a setup on Windows, a disk image on macOS (docs/install.md). Linux comes later
# (docs/milestones.md, M9).

set(CPACK_PACKAGE_NAME highraven)
set(CPACK_PACKAGE_VENDOR "Rangel Reale")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "A dashboard of AI coding sessions across several computers")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_VERBATIM_VARIABLES ON)

if(WIN32)
    include(HighRavenPackage_windows)
elseif(APPLE)
    include(HighRavenPackage_mac)
endif()
