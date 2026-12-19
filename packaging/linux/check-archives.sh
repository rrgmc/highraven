#!/bin/bash
# Tries the finished archives on clean systems without Qt, each in a container of its own that goes
# away afterwards: check-inside.sh says what is tried. Needs Docker.
#
#   bash packaging/linux/check-archives.sh <folder with the archives> [<image>...]

set -euo pipefail
[ $# -gt 0 ] || {
    echo "usage: check-archives.sh <folder with the archives> [<image>...]" >&2
    exit 2
}
# pwd -W is the path that Docker understands in Git Bash on Windows, which also rewrites others.
archives=$(cd "$1" && { pwd -W 2> /dev/null || pwd; })
here=$(cd "$(dirname "$0")" && { pwd -W 2> /dev/null || pwd; })
export MSYS_NO_PATHCONV=1
shift
# The oldest of each family, and the usual ones of today.
[ $# -gt 0 ] || set -- almalinux:9 ubuntu:22.04 debian:12 ubuntu:24.04 debian:13-slim fedora:42

logs=$(mktemp -d)
trap 'rm -rf "${logs:?}"' EXIT
pids=()
for image in "$@"; do
    # The proxy variables only when they are set here.
    docker run --rm --init -e http_proxy -e https_proxy \
        -v "$archives:/archives:ro" -v "$here:/checks:ro" \
        "$image" sh /checks/check-inside.sh > "$logs/${image//[:\/]/-}" 2>&1 &
    pids+=($!)
done

failed=0
for image in "$@"; do
    code=0
    wait "${pids[0]}" || code=$?
    pids=("${pids[@]:1}")
    echo "== $image"
    cat "$logs/${image//[:\/]/-}"
    [ "$code" = 0 ] || { echo "FAILED  $image"; failed=1; }
done
[ "$failed" = 0 ] && echo "all well"
exit "$failed"
