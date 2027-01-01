# mirante-dashboard (https://github.com/rrgmc/mirante-dashboard), the dashboards and the look of the
# apps: the targets Mirante::Dashboard and Mirante::Look (docs/design.md, "The dashboards as a
# library"). It was made from code of High Raven, needs only Qt Widgets, and is compiled with our Qt.
#
# To build with a checkout of it in place of the release, configure with
# -DFETCHCONTENT_SOURCE_DIR_MIRANTE_DASHBOARD=<its folder>.

include(FetchContent)

FetchContent_Declare(mirante_dashboard
    URL https://github.com/rrgmc/mirante-dashboard/archive/refs/tags/v1.1.1.tar.gz
    URL_HASH SHA256=8cb47ae2b3e67d169e7a0c55f7beff23063db42e9e780c2e59f675e6410707a5
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM) # its headers never trip our warnings, which are errors
FetchContent_MakeAvailable(mirante_dashboard)

# The options of our own code, without its warnings. The thread sanitizer needs all code to have it.
foreach(target mirante_look mirante_dashboard)
    highraven_harden(${target})
    highraven_sanitize(${target})
endforeach()
