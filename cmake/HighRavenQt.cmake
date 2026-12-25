# Finds the pinned Qt, only where scripts/setup.* put it: below the QT_ROOT environment variable, or
# else in .qt/ at the repository root. The presets name the folder below that root in aqtinstall's
# layout, such as 6.10.3/msvc2022_64. A Qt on the PATH is never used.

set(HIGHRAVEN_QT_SUBDIR "" CACHE STRING "Qt's folder below QT_ROOT or .qt (set by the presets)")
if(NOT HIGHRAVEN_QT_SUBDIR MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)/")
    message(FATAL_ERROR "HIGHRAVEN_QT_SUBDIR is not set. Configure with a preset: cmake --list-presets")
endif()
set(highraven_qt_version "${CMAKE_MATCH_1}")

if(NOT "$ENV{QT_ROOT}" STREQUAL "")
    file(TO_CMAKE_PATH "$ENV{QT_ROOT}" highraven_qt_root)
else()
    set(highraven_qt_root "${CMAKE_SOURCE_DIR}/.qt")
endif()
# A preset cannot tell the processor, so those for Linux name the folder of x86-64.
set(highraven_qt_subdir "${HIGHRAVEN_QT_SUBDIR}")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    string(REGEX REPLACE "/gcc_64$" "/gcc_arm64" highraven_qt_subdir "${highraven_qt_subdir}")
endif()
set(HIGHRAVEN_QT_DIR "${highraven_qt_root}/${highraven_qt_subdir}")

if(NOT IS_DIRECTORY "${HIGHRAVEN_QT_DIR}/lib/cmake/Qt6")
    message(FATAL_ERROR "No Qt at ${HIGHRAVEN_QT_DIR}. Run scripts/setup.ps1 or scripts/setup.sh.")
endif()

# Qt itself was linked with libGL. CMake would link our programs with libOpenGL as well, which many
# desktops do not have.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(OpenGL_GL_PREFERENCE LEGACY)
endif()
# CorePrivate is for tests/support/VirtualTime.h and GuiPrivate is for
# tests/support/VirtualTime_gui.cpp alone. The version is exact, so what is private in Qt cannot
# change unseen.
set(QT_NO_PRIVATE_MODULE_WARNING ON)
find_package(Qt6 ${highraven_qt_version} EXACT REQUIRED
    COMPONENTS Core CorePrivate Gui GuiPrivate HttpServer Network Sql Svg Test Widgets
    PATHS "${HIGHRAVEN_QT_DIR}" NO_DEFAULT_PATH)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux") # for the notifications
    find_package(Qt6 ${highraven_qt_version} EXACT REQUIRED
        COMPONENTS DBus
        PATHS "${HIGHRAVEN_QT_DIR}" NO_DEFAULT_PATH)
endif()

# A session's page in a tab of High Raven (src/web), with Qt WebEngine. Off on Linux, whose
# archives would need more than Qt's libraries for it (docs/design.md, "The page in a tab
# Raven"), and with sanitizers, as Chromium's processes are not built for them.
if(WIN32 OR (APPLE AND NOT HIGHRAVEN_SANITIZE))
    set(highraven_web_default ON)
else()
    set(highraven_web_default OFF)
endif()
option(HIGHRAVEN_WEB "Show sessions' web pages in windows of High Raven" ${highraven_web_default})
if(HIGHRAVEN_WEB)
    find_package(Qt6 ${highraven_qt_version} EXACT REQUIRED
        COMPONENTS WebEngineWidgets
        PATHS "${HIGHRAVEN_QT_DIR}" NO_DEFAULT_PATH)
endif()

# CMake keeps the Qt it found first, whatever QT_ROOT says later.
file(REAL_PATH "${Qt6_DIR}" highraven_qt_found)
file(REAL_PATH "${HIGHRAVEN_QT_DIR}/lib/cmake/Qt6" highraven_qt_wanted)
if(NOT highraven_qt_found STREQUAL highraven_qt_wanted)
    message(FATAL_ERROR "This build folder uses the Qt at ${Qt6_DIR}. Configure it with --fresh.")
endif()

qt_standard_project_setup()
