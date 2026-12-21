#!/bin/sh
# Takes High Raven off this computer, as far as it is in this folder: first its hooks out of the
# agents' settings, as without their program every session would show an error for each, then its
# files. What it has stored stays in ~/.highraven.

set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

runs() { # <program>, from this folder
    for process in /proc/[0-9]*; do
        [ "$(readlink "$process/exe" 2> /dev/null)" != "$HERE/$1" ] || return 0
    done
    return 1
}
not_stopped() { # <program>
    echo "$1 could not be stopped, so its files were not removed"
    exit 1
}

if [ -x highraven-collector ]; then
    if ! ./highraven-collector uninstall; then
        echo "highraven-collector: the hooks could not be taken out, so nothing was removed"
        exit 1
    fi
    ./highraven-collector autostart off > /dev/null || true
fi
if [ -x highraven ]; then
    ./highraven autostart off > /dev/null || true
    if runs highraven; then ./highraven quit > /dev/null || not_stopped "High Raven"; fi
fi
if [ -x highraven-collector ]; then
    ./highraven-collector stop > /dev/null || not_stopped "The collector"
fi
[ ! -e install-desktop.sh ] || sh install-desktop.sh --remove

rm -rf lib plugins licenses share new swapping old-lib old-plugins old-licenses old-share
rm -f LICENSE VERSION was-running install.sh uninstall.sh install-desktop.sh \
    highraven highraven-hook highraven-collector highraven-collector-tray \
    highraven-collector.service
cd ..
rmdir "$HERE" 2> /dev/null || echo "What else is in $HERE stays."
echo "It is removed. For a clean end, delete the folder ~/.highraven too."
