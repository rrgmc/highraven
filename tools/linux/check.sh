#!/bin/sh
# Runs inside the container of tools/linux/Dockerfile: builds the sources mounted at /src with each
# preset named, and runs the tests. The sources are copied first, so the mount stays untouched and
# the build does not go through it.
set -eu

[ $# -gt 0 ] || set -- linux
JOBS=${JOBS:-8}

# tst_nothinglost starts 300 hooks at once, and some versions of Docker allow 1,024 open files.
ulimit -Sn 65536 2> /dev/null || ulimit -Sn "$(ulimit -Hn)"

tar -C /src --exclude=./build --exclude=./.qt --exclude=./.git --exclude=./.claude \
    --exclude=./local -cf - . | tar -C /work -xf -
cd /work
export CMAKE_CXX_COMPILER_LAUNCHER=ccache

check() { # check <preset> [command to run everything through]
    preset=$1
    shift
    "$@" cmake --preset "$preset"
    "$@" cmake --build --preset "$preset" -j "$JOBS"
    "$@" ctest --preset "$preset" -j "$JOBS"
}

for name in "$@"; do
    echo "== $name"
    case $name in
    *tsan)
        # The thread sanitizer needs the memory where it expects it, which the kernel's random
        # addresses no longer allow. Docker forbids turning them off unless told otherwise.
        if ! setarch -R true 2>/dev/null; then
            echo "$name needs docker run --security-opt seccomp=unconfined" >&2
            exit 1
        fi
        setarch -R sh /src/tools/linux/build-qt-tsan.sh
        (
            export QT_ROOT=/opt/qt-tsan
            export TSAN_OPTIONS=suppressions=/src/tools/linux/tsan.supp
            check "$name" setarch -R
        )
        ;;
    *) check "$name" env ;;
    esac
done
