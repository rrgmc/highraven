#!/bin/bash
# Runs inside the container of packaging/linux/Dockerfile.build: builds the sources mounted at /src,
# runs the tests, and writes the three archives to /out. The sources are copied first, as in
# tools/linux/check.sh.
set -euo pipefail

JOBS=${JOBS:-8}
set +u # not for the script of the compiler
# shellcheck source=/dev/null # in the container
. /opt/rh/gcc-toolset-14/enable
set -u

tar -C /src --exclude=./build --exclude=./.qt --exclude=./.git --exclude=./.claude \
    --exclude=./local -cf - . | tar -xf -
export CMAKE_CXX_COMPILER_LAUNCHER=ccache

cmake --preset linux
cmake --build --preset linux -j "$JOBS"
ctest --preset linux -j "$JOBS"

cmake --build --preset linux -j "$JOBS" --target highraven_linux_icons
cmake --install build/linux --config Release --strip --prefix "$PWD/install"
version=$(sed -n 's/^project(highraven VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
# The folder's name has no version: the hooks hold its path, and an upgrade is unpacked over it.
for folder in highraven highraven-reporter highraven-collector; do
    tar -C install --owner=0 --group=0 --numeric-owner --sort=name -cf - "$folder" |
        gzip -9 > "/out/$folder-$version-linux-x64.tar.gz"
done
ls -l /out
