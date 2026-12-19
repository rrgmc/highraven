#!/bin/sh
# Takes Reporter off this computer: first its hooks out of the agents' settings, as without their
# program every session would show an error for each, then its files. What it has stored stays in
# ~/.highraven.

set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

if [ -x highraven-reporter ]; then
    if ! ./highraven-reporter uninstall; then
        echo "highraven-reporter: the hooks could not be taken out, so nothing was removed"
        exit 1
    fi
    ./highraven-reporter autostart off > /dev/null || true
    if ! ./highraven-reporter stop > /dev/null; then
        echo "highraven-reporter: it could not be stopped, so its files were not removed"
        exit 1
    fi
fi
rm -rf lib plugins licenses new swapping old-lib old-plugins old-licenses
rm -f LICENSE VERSION highraven-reporter highraven-hook install.sh uninstall.sh
cd ..
rmdir "$HERE" 2> /dev/null || echo "What else is in $HERE stays."
echo "Reporter is removed. For a clean end, delete the folder ~/.highraven too."
