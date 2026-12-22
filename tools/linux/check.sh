#!/bin/sh
# Runs inside the container of tools/linux/Dockerfile: builds the sources mounted at /src with each
# preset named, and runs the tests. The sources are copied first, so the mount stays untouched and
# the build does not go through it.
#
# Runs take turns, through a lock in the cache's volume: a run uses every processor, and several at
# once only slow each other down and make tests that measure time fail.
set -eu

[ $# -gt 0 ] || set -- linux
export JOBS="${JOBS:-$(nproc)}"

# tst_nothinglost starts 300 hooks at once, and some versions of Docker allow 1,024 open files.
ulimit -Sn 65536 2> /dev/null || ulimit -Sn "$(ulimit -Hn)"

tar -C /src --exclude=./build --exclude=./.qt --exclude=./.git --exclude=./.claude \
    --exclude=./local -cf - . | tar -C /work -xf -
cd /work
export CMAKE_CXX_COMPILER_LAUNCHER=ccache

# The sources are copied by now, so a run tests what was there when it was started. The lock goes
# with the container, however it ends.
exec 8>>/ccache/run.lock
if ! flock -n 8; then
    echo "== waiting for the run in container $(cat /ccache/run.holder 2>/dev/null || echo unknown)"
    flock 8
fi
echo "$(hostname), started $(date -u '+%H:%M') UTC" > /ccache/run.holder

# Kept in the volume, so it holds for every branch. The default, 5 GB, is too small for several.
ccache --max-size=20G > /dev/null

# TRIM_CCACHE, which CI sets: after each build, drop from ccache what this run did not use, so that
# the cache CI keeps holds one build and not every older one too, and say how well it served.
if [ -n "${TRIM_CCACHE:-}" ]; then
    ccache --zero-stats > /dev/null
fi
STARTED=$(date +%s)
CONFIGURE=""

check() { # check <preset> [command to run everything through]
    preset=$1
    shift
    # shellcheck disable=SC2086 # CONFIGURE holds options without spaces
    "$@" cmake --preset "$preset" $CONFIGURE
    "$@" cmake --build --preset "$preset" -j "$JOBS"
    if [ -n "${TRIM_CCACHE:-}" ]; then
        ccache --evict-older-than "$(($(date +%s) - STARTED + 1))s" > /dev/null \
            || echo "ccache kept its old files" >&2
        ccache --show-stats
    fi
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
            # moc and uic of that Qt run with the sanitizer too, six times slower, and AUTOMOC runs
            # them for every target: half of the build. The ones of the plain Qt of the same
            # version write the same files.
            case "$(uname -m)" in aarch64 | arm64) arch=gcc_arm64 ;; *) arch=gcc_64 ;; esac
            tools=$QT_ROOT/$(sed -n 's/^QT_VERSION=//p' /src/scripts/setup.sh)/$arch/libexec
            CONFIGURE="-DCMAKE_AUTOMOC_EXECUTABLE=$tools/moc -DCMAKE_AUTOUIC_EXECUTABLE=$tools/uic"
            export QT_ROOT=/opt/qt-tsan
            export TSAN_OPTIONS=suppressions=/src/tools/linux/tsan.supp
            check "$name" setarch -R
        )
        ;;
    *asan)
        # Without the list of what was left out: some tests read all that a program writes.
        check "$name" env LSAN_OPTIONS=suppressions=/src/tools/linux/lsan.supp:print_suppressions=0
        ;;
    *) check "$name" env ;;
    esac
done
