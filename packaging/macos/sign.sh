#!/bin/sh
# Signs an installed app after its Qt was put in: that changes programs, and macOS on Apple silicon
# starts no unsigned code. From the inside out, as the signature of a bundle covers what is in it.
#
#   sh packaging/macos/sign.sh <app> <identity>
#
# The identity "-" signs ad hoc: a downloaded copy then needs Open Anyway in System Settings. A
# Developer ID gets the hardened runtime and the time stamp that notarizing needs.

set -eu
APP=$1
IDENTITY=$2
OPTIONS=
[ "$IDENTITY" = "-" ] || OPTIONS="--options runtime --timestamp"

sign() {
    # shellcheck disable=SC2086 # several options
    codesign --force $OPTIONS --sign "$IDENTITY" "$1"
}

find "$APP/Contents/PlugIns" -type f -name '*.dylib' | while read -r file; do sign "$file"; done
find "$APP/Contents/Frameworks" -maxdepth 1 -type f -name '*.dylib' |
    while read -r file; do sign "$file"; done
# The process that runs the web pages, which only the UI has. Chromium needs more than the app may do.
PAGES="$APP/Contents/Frameworks/QtWebEngineCore.framework/Versions/A/Helpers/QtWebEngineProcess.app"
if [ -d "$PAGES" ]; then
    # shellcheck disable=SC2086 # several options
    codesign --force $OPTIONS --entitlements "$(dirname "$0")/webengine.entitlements" \
        --sign "$IDENTITY" "$PAGES"
fi
find "$APP/Contents/Frameworks" -maxdepth 1 -type d -name '*.framework' |
    while read -r folder; do sign "$folder"; done
MAIN=$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$APP/Contents/Info.plist")
find "$APP/Contents/MacOS" -type f | while read -r file; do
    [ "$(basename "$file")" = "$MAIN" ] || sign "$file"
done
sign "$APP"
codesign --verify --strict --deep "$APP"
