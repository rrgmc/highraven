#!/bin/sh
# Builds the pinned Qt with the thread sanitizer into /opt/qt-tsan, a volume, unless it is there.
# check.sh runs it, inside the container. It takes some minutes, once.
#
# The sanitizer only understands a lock whose code was built with it. With the prebuilt Qt it
# reports correct programs, such as any that sends a signal from one thread to another, and some of
# those reports are in our own code, where hiding them would hide real ones.
set -eu

VERSION=$(sed -n 's/^QT_VERSION=//p' /src/scripts/setup.sh)
case "$(uname -m)" in aarch64 | arm64) ARCH=gcc_arm64 ;; *) ARCH=gcc_64 ;; esac
PREFIX=/opt/qt-tsan/$VERSION/$ARCH
DONE=$PREFIX/.complete
JOBS=${JOBS:-8}

# One container builds it; others that start meanwhile wait here.
exec 9>/opt/qt-tsan/.lock
flock 9
[ ! -f "$DONE" ] || exit 0
rm -rf "$PREFIX"

BUILD=$(mktemp -d)
cd "$BUILD"
uv run --locked --script /src/scripts/setup.qt.py install-src linux desktop "$VERSION" -O "$BUILD/src" \
    --archives qtbase qtsvg qtimageformats qtwebsockets qthttpserver
SRC=$BUILD/src/$VERSION/Src

# Without GLib, whose event loop was not built with the sanitizer either.
mkdir qtbase && cd qtbase
"$SRC/qtbase/configure" -prefix "$PREFIX" -release -sanitize thread -no-glib -no-opengl \
    -nomake examples -nomake tests
cmake --build . --parallel "$JOBS"
cmake --install . >/dev/null

for module in qtsvg qtimageformats qtwebsockets qthttpserver; do
    mkdir "$BUILD/$module" && cd "$BUILD/$module"
    "$PREFIX/bin/qt-configure-module" "$SRC/$module"
    cmake --build . --parallel "$JOBS"
    cmake --install . >/dev/null
done

cd / && rm -rf "$BUILD"
touch "$DONE"
