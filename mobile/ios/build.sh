#!/usr/bin/env bash
# Tests the package Core on this Mac, builds the app for the simulator, with no certificate, and runs
# the app's own tests in a simulator of their own, which is deleted at the end.
#
#   build.sh             all of it, as CI does
#   build.sh core        only the tests of Core, which take seconds
#   build.sh app         only the app and its tests
#
# SIMULATOR is the ID of a simulator to use instead, which stays: that is faster, as a new one starts
# slowly. VERSION is that of the app, such as 1.2.3 (version.sh). Everything built goes to the
# folder build.
set -euo pipefail
cd "$(dirname "$0")"

what=${1:-all}
case $what in all | core | app) ;; *) echo "Not known: $what" >&2 && exit 2 ;; esac

. ./version.sh

if [ "$what" != app ]; then
    xcrun swift test --package-path Core --scratch-path build/core
fi
[ "$what" != core ] || exit 0

build() {
    # The simulator needs a signature for the Keychain to work, and takes one without a certificate.
    xcodebuild "$@" -project HighRaven.xcodeproj -scheme HighRaven -derivedDataPath build/DerivedData \
        -quiet CODE_SIGN_STYLE=Manual CODE_SIGN_IDENTITY=- DEVELOPMENT_TEAM= "${version_settings[@]}"
}

build build-for-testing -destination 'generic/platform=iOS Simulator'

# One of its own, so that a run in another worktree does not replace the app in the middle of a test.
simulator=${SIMULATOR:-}
if [ -z "$simulator" ]; then
    simulator=$(xcrun simctl create "High Raven tests" com.apple.CoreSimulator.SimDeviceType.iPhone-17)
    trap 'xcrun simctl shutdown "$simulator" 2> /dev/null || true; xcrun simctl delete "$simulator"' EXIT
    # xcodebuild can launch the app before a new one is ready: "did not return a process handle nor launch error".
    xcrun simctl bootstatus "$simulator" -b > /dev/null
fi
# With -quiet xcodebuild names the tests that failed, but not why.
results=build/AppTests.xcresult
rm -rf "$results"
# The variable lets SwiftUI compare rows by their content from the start, where a new simulator can take minutes
# to begin (docs/platforms.md, "iOS").
if ! TEST_RUNNER_AG_ASYNC_LAYOUTS=0 build test-without-building -destination "id=$simulator" -parallel-testing-enabled NO \
    -resultBundlePath "$results"; then
    xcrun xcresulttool get test-results summary --path "$results" | grep -E '"(testName|failureText)"' >&2 || true
    exit 1
fi
echo "Built build/DerivedData/Build/Products/Debug-iphonesimulator/HighRaven.app"
