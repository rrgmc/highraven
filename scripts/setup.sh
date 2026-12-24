#!/bin/sh
# Downloads the prebuilt Qt that High Raven builds against, on macOS and Linux (x86-64 and ARM64). It goes
# into the folder named by the QT_ROOT environment variable, for a Qt folder that several projects
# share, or else into .qt/ at the repository root. Requires uv (https://docs.astral.sh/uv/).
#
# The Qt version is pinned here, in setup.ps1 and in CMakePresets.json: change all three together.

set -eu

QT_VERSION=6.10.3

case "$(uname -s)" in
Darwin)
    QT_HOST=mac
    QT_ARCH=clang_64
    QT_ARCH_DIR=macos
    # For the pages of sessions (HIGHRAVEN_WEB in cmake/HighRavenQt.cmake): Qt WebEngine, and what
    # it needs.
    QT_ARCHIVES='qtbase qtsvg qtdeclarative'
    QT_WEB_MODULES='qtwebengine qtwebchannel qtpositioning'
    QT_LIB_SUFFIX=.dylib
    ;;
Linux)
    case "$(uname -m)" in
    aarch64 | arm64)
        QT_HOST=linux_arm64
        QT_ARCH=linux_gcc_arm64
        QT_ARCH_DIR=gcc_arm64
        ;;
    *)
        QT_HOST=linux
        QT_ARCH=linux_gcc_64
        QT_ARCH_DIR=gcc_64
        ;;
    esac
    QT_ARCHIVES='qtbase qtsvg icu'
    QT_WEB_MODULES=
    QT_LIB_SUFFIX=.so
    ;;
*)
    echo "Not a system this script knows. On Windows run scripts/setup.ps1." >&2
    exit 1
    ;;
esac

ROOT=$(cd "$(dirname "$0")/.." && pwd)
QT_INSTALL_ROOT=${QT_ROOT:-$ROOT/.qt}
QT_DIR="$QT_INSTALL_ROOT/$QT_VERSION/$QT_ARCH_DIR"

# Each part that must be there, so that a shared Qt folder made for another project, with fewer
# modules, gets the missing ones.
if [ -d "$QT_DIR/lib/cmake/Qt6HttpServer" ] &&
    [ -d "$QT_DIR/lib/cmake/Qt6WebSockets" ] &&
    { [ -z "$QT_WEB_MODULES" ] || [ -d "$QT_DIR/lib/cmake/Qt6WebEngineWidgets" ]; } &&
    [ -f "$QT_DIR/plugins/imageformats/libqsvg$QT_LIB_SUFFIX" ] &&
    [ -f "$QT_DIR/plugins/imageformats/libqwebp$QT_LIB_SUFFIX" ]; then
    echo "Qt $QT_VERSION already installed at $QT_DIR"
    exit 0
fi

if ! command -v uv >/dev/null 2>&1; then
    echo "uv is required. Install it from https://docs.astral.sh/uv/ and run this script again." >&2
    exit 1
fi

# shellcheck disable=SC2086 # the archives and the modules are separate words
uv run --locked --script "$(dirname "$0")/setup.qt.py" install-qt "$QT_HOST" desktop "$QT_VERSION" "$QT_ARCH" \
    -O "$QT_INSTALL_ROOT" --archives $QT_ARCHIVES -m qthttpserver qtwebsockets qtimageformats $QT_WEB_MODULES

echo "Qt $QT_VERSION installed at $QT_DIR"
