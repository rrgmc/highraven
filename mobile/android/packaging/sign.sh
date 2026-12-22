#!/usr/bin/env bash
# Signs the APK that `gradlew assembleRelease -Punsigned` made. The APK is only data here: nothing of
# it runs, and neither does Gradle, so the release does this where the key is and nothing else.
#
#   KEYSTORE=<file> KEYSTORE_PASSWORD=… KEY_ALIAS=… KEY_PASSWORD=… sign.sh <unsigned.apk> <signed.apk>
#
# It needs ANDROID_HOME. No secret is on a command line, where other programs could read it.
set -euo pipefail

unsigned=$1
signed=$2
. "$(dirname "$0")/build-tools.sh"

for name in KEYSTORE KEYSTORE_PASSWORD KEY_ALIAS KEY_PASSWORD; do
    [ -n "${!name:-}" ] || fail "$name is empty: a release has to be signed"
done
export KEYSTORE_PASSWORD KEY_PASSWORD

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# Before signing, as it would break the signature. 16: the pages of memory of newer devices, in KB.
"$build_tools/zipalign" -P 16 -f 4 "$unsigned" "$work/aligned.apk"

# apksigner takes the passwords from the environment, but the alias only as an argument. Java reads
# those from a file too, where a backslash and a quote are escaped.
quoted() {
    local text=${1//\\/\\\\}
    printf '"%s"' "${text//\"/\\\"}"
}
(
    umask 077
    {
        printf -- '-jar '
        quoted "$build_tools/lib/apksigner.jar"
        printf ' sign --ks-key-alias '
        quoted "$KEY_ALIAS"
        printf '\n'
    } > "$work/arguments"
)
"$java" "@$work/arguments" --ks "$KEYSTORE" --ks-pass env:KEYSTORE_PASSWORD \
    --key-pass env:KEY_PASSWORD --v4-signing-enabled false --out "$signed" "$work/aligned.apk"
