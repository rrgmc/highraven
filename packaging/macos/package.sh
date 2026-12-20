#!/bin/sh
# Makes the installer of the signed apps, and with a Developer ID has Apple notarise it.
#
#   sh packaging/macos/package.sh <folder with the apps> <installer> <identity>
#
# The identity "-" leaves the installer unsigned. "Developer ID Installer" signs and notarises it,
# which needs an App Store Connect API key: NOTARY_KEY (the path of the .p8 file), NOTARY_KEY_ID and
# NOTARY_ISSUER.

set -eu
umask 022 # the installed apps get the permissions of the copies made here
FOLDER=$1
PACKAGE=$2
IDENTITY=$3
SOURCE=$(dirname "$0")/installer
IDENTIFIER=com.rangelreale.highraven
INFO="$FOLDER/High Raven Reporter.app/Contents/Info.plist"
VERSION=$(plutil -extract CFBundleShortVersionString raw "$INFO")
SYSTEM=$(plutil -extract LSMinimumSystemVersion raw "$INFO")
ARCHITECTURES=$(lipo -archs "$FOLDER/High Raven Reporter.app/Contents/MacOS/highraven-hook" |
    xargs | tr ' ' ',')

WORK=$(mktemp -d)
trap 'rm -rf "${WORK:?}"' EXIT
mkdir "$WORK/packages" "$WORK/resources"

scripts() { # <component>: its scripts, with what they share
    mkdir -p "$WORK/scripts/$1"
    cp "$SOURCE/$1"/*install "$SOURCE/common.sh" "$WORK/scripts/$1/"
    chmod 755 "$WORK/scripts/$1"/*install
}

files() { # <component> [<option>...]: its files, in a folder that stands for the disk
    name=$1
    shift
    root="$WORK/roots/$name"
    list="$WORK/$name.plist"
    pkgbuild --analyze --root "$root" "$list" > /dev/null
    app=0
    while plutil -extract "$app" xml1 -o /dev/null "$list" > /dev/null 2>&1; do
        # Or the installer puts an app where it finds a copy of it, such as in Downloads.
        plutil -replace "$app.BundleIsRelocatable" -bool false "$list"
        plutil -replace "$app.BundleIsVersionChecked" -bool false "$list"
        # All of it, or a file of the old version breaks the signature.
        plutil -replace "$app.BundleOverwriteAction" -string upgrade "$list"
        app=$((app + 1))
    done
    pkgbuild --root "$root" --component-plist "$list" --install-location / \
        --identifier "$IDENTIFIER.$name" --version "$VERSION" "$@" "$WORK/packages/$name.pkg"
}

only_scripts() { # <component>
    scripts "$1"
    pkgbuild --nopayload --scripts "$WORK/scripts/$1" --version "$VERSION" \
        --identifier "$IDENTIFIER.$(echo "$1" | tr -d -)" "$WORK/packages/$1.pkg"
}

mkdir -p "$WORK/roots/main/Applications" "$WORK/roots/collector/Applications" \
    "$WORK/roots/main/Library/Application Support/High Raven"
cp -R "$FOLDER/High Raven.app" "$FOLDER/High Raven Reporter.app" "$WORK/roots/main/Applications/"
cp -R "$FOLDER/High Raven Collector.app" "$WORK/roots/collector/Applications/"
uninstall="$WORK/roots/main/Library/Application Support/High Raven/Uninstall High Raven.command"
cp "$SOURCE/uninstall.command" "$uninstall"
chmod 755 "$uninstall"

scripts main
files main --scripts "$WORK/scripts/main"
files collector
only_scripts start-ui
only_scripts start-reporter
only_scripts start-collector
only_scripts finish

sed -e "s/@VERSION@/$VERSION/" -e "s/@SYSTEM@/$SYSTEM/" -e "s/@ARCHITECTURES@/$ARCHITECTURES/" \
    "$SOURCE/distribution.xml.in" > "$WORK/distribution.xml"
cp "$SOURCE/conclusion.html" "$WORK/resources/"
set -- --distribution "$WORK/distribution.xml" --package-path "$WORK/packages" \
    --resources "$WORK/resources"
if [ "$IDENTITY" != "-" ]; then
    # Unlike codesign, productbuild wants the whole name of the certificate.
    NAME=$(security find-identity -v | sed -n "s/.*\"\($IDENTITY.*\)\".*/\1/p" | head -n 1)
    set -- "$@" --sign "${NAME:-$IDENTITY}" --timestamp
fi
productbuild "$@" "$PACKAGE"
[ "$IDENTITY" != "-" ] || exit 0

notary() {
    xcrun notarytool "$@" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER"
}

# notarytool can exit with 0 for a package that Apple refused.
RESULT=$(notary submit "$PACKAGE" --wait)
echo "$RESULT"
if ! echo "$RESULT" | grep -q "status: Accepted"; then
    echo "Apple refused it:" >&2
    notary log "$(echo "$RESULT" | awk '/^ *id:/ { print $2; exit }')" >&2 || true
    exit 1
fi
attempt=1
until xcrun stapler staple "$PACKAGE"; do # Apple's server has the ticket a moment later
    [ "$attempt" -lt 5 ] || exit 1
    attempt=$((attempt + 1))
    sleep 20
done
spctl --assess --type install --verbose "$PACKAGE"
