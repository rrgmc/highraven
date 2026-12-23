#!/usr/bin/env bash
# Checks an unsigned .ipa before it is published: our app, the version given with its build number, for
# real devices with iOS 17 or later, with no signature or profile, nothing of a debug build, and no
# path of the computer that made it.
#
#   check.sh <file.ipa> <version, such as 1.2.3 or 1.2.3-rc.1>
set -euo pipefail

ipa=$1
VERSION=$2
here=$(cd "$(dirname "$0")" && pwd)
. "$here/version.sh"

fail() {
    echo "${GITHUB_ACTIONS:+::error::}$ipa: $*" >&2
    exit 1
}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
unzip -q "$ipa" -d "$work" || fail "is no zip file"
app=$work/Payload/HighRaven.app
[ "$(cd "$work" && echo * Payload/*)" = "Payload Payload/HighRaven.app" ] ||
    fail "has something else than Payload/HighRaven.app"

expect() {
    local found
    found=$(plutil -extract "$1" raw -o - "$app/Info.plist") || fail "has no $1"
    [ "$found" = "$2" ] || fail "has $1 $found, not $2"
    echo "$1: $found"
}
expect CFBundleIdentifier com.rangelreale.highraven
expect HighRavenVersion "$VERSION"
for setting in "${version_settings[@]}"; do
    case $setting in
        MARKETING_VERSION=*) expect CFBundleShortVersionString "${setting#*=}" ;;
        CURRENT_PROJECT_VERSION=*) expect CFBundleVersion "${setting#*=}" ;;
    esac
done
expect MinimumOSVersion 17.0
expect CFBundleSupportedPlatforms.0 iPhoneOS

# Every program and library in the app, as a signature or a debug build can be in any of them.
while IFS= read -r -d '' file; do
    [[ $(file -b "$file") == Mach-O* ]] || continue
    name=${file#"$app/"}
    [ "$(lipo -archs "$file")" = arm64 ] || fail "$name is not for arm64 alone"
    commands=$(otool -l "$file")
    grep -A 3 LC_BUILD_VERSION <<< "$commands" | grep -q 'platform 2$' || fail "$name is not for a real device"
    if grep -q LC_CODE_SIGNATURE <<< "$commands"; then fail "$name is signed"; fi
done < <(find "$app" -type f -print0)
[ -f "$app/HighRaven" ] || fail "has no program"

found=$(find "$app" -name _CodeSignature -o -name '*.mobileprovision')
[ -z "$found" ] || fail "has a signature or a profile: ${found//"$app/"/}"

# The name of a page in Sample.swift, which only debug builds have. Were it renamed there, this would
# find nothing in any build.
page=cameraRefused
grep -q "case .*$page" "$here/HighRaven/UI/Sample.swift" || fail "cannot be checked: Sample.swift has no $page"
if grep -rqa "$page" "$app"; then fail "has the sample pages of a debug build"; fi

# Xcode runs only on a Mac, where these start with /Users. The invented sessions have some in /home.
if grep -rqa /Users/ "$app"; then fail "has a path of the computer that made it"; fi

echo "$ipa is ready to publish"
