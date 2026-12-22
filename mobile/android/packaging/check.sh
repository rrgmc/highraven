#!/usr/bin/env bash
# Checks an APK before it is published: signed, and not with a debug key; our package; the version
# given, with the code that app/build.gradle.kts gives it; not debuggable; aligned.
#
#   check.sh <apk> <version, such as 1.2.3 or 1.2.3-rc.1>
#
# It needs ANDROID_HOME. An update installs only when its certificate is the one of the installed app,
# so with CERTIFICATE_SHA256, as the release sets it, any other certificate is refused.
set -euo pipefail

apk=$1
version=$2
. "$(dirname "$0")/build-tools.sh"

certificates=$("$java" -jar "$build_tools/lib/apksigner.jar" verify --print-certs "$apk") ||
    fail "$apk is not signed, or was changed since"
echo "$certificates"
if grep -qi 'CN=Android Debug' <<< "$certificates"; then
    fail "$apk is signed with a debug key"
fi
if [ -n "${CERTIFICATE_SHA256:-}" ]; then
    found=$(sed -n 's/.*certificate SHA-256 digest: *//p' <<< "$certificates" | tr -d '\r' | sort -u)
    [ "$found" = "$CERTIFICATE_SHA256" ] || fail "$apk is signed with another key than the app's"
fi

"$build_tools/zipalign" -c -P 16 4 "$apk" || fail "$apk is not aligned"

about=$("$build_tools/aapt2" dump badging "$apk" | tr -d '\r')
package=$(head -n 1 <<< "$about")
echo "$package"
IFS=. read -r major minor patch <<< "${version%%-*}"
code=$((10#$major * 10000 + 10#$minor * 100 + 10#$patch))
for expected in "name='com.rangelreale.highraven'" "versionCode='$code'" "versionName='$version'"; do
    [[ $package == *" $expected"* ]] || fail "$apk does not have $expected"
done
if grep -q '^application-debuggable' <<< "$about"; then
    fail "$apk can be debugged"
fi
echo "$apk is ready to publish"
