#!/bin/sh
# Makes the disk image of apps that are signed with a Developer ID, and has Apple notarise it. The
# release workflow uses this rather than `cpack`, which would run the build's own scripts beside the
# signing secrets. The layout is the one that cpack makes.
#
#   sh packaging/macos/disk-image.sh <folder with the apps> <disk image> <identity>
#
# Needs an App Store Connect API key: NOTARY_KEY (the path of the .p8 file), NOTARY_KEY_ID and
# NOTARY_ISSUER.

set -eu
FOLDER=$1
IMAGE=$2
IDENTITY=$3

again() { # runs a command up to five times: hdiutil and Apple's server fail now and then
    attempt=1
    until "$@"; do
        [ "$attempt" -lt 5 ] || return 1
        attempt=$((attempt + 1))
        sleep 20
    done
}

notary() {
    xcrun notarytool "$@" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER"
}

STAGE=$(mktemp -d)
trap 'rm -rf "$STAGE"' EXIT
cp -R "$FOLDER"/*.app "$STAGE/"
ln -s /Applications "$STAGE/Applications"
again hdiutil create -volname "High Raven" -srcfolder "$STAGE" -format UDZO -ov "$IMAGE"
codesign --sign "$IDENTITY" --timestamp "$IMAGE"

# notarytool can exit with 0 for an image that Apple refused.
RESULT=$(notary submit "$IMAGE" --wait)
echo "$RESULT"
if ! echo "$RESULT" | grep -q "status: Accepted"; then
    echo "Apple refused it:" >&2
    notary log "$(echo "$RESULT" | awk '/^ *id:/ { print $2; exit }')" >&2 || true
    exit 1
fi
again xcrun stapler staple "$IMAGE"
spctl --assess --type open --context context:primary-signature --verbose "$IMAGE"
