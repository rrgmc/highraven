#!/usr/bin/env bash
# Makes build/highraven-<version>-ios-unsigned.ipa, the app for real devices without a signature, and
# checks it. Whoever installs it signs it first (docs/install.md). It needs no team and no certificate,
# and takes no notice of the team in Local.xcconfig.
#
# VERSION is that of the app, such as 1.2.3 (version.sh).
set -euo pipefail
cd "$(dirname "$0")"

. ./version.sh

ipa=build/highraven-$VERSION-ios-unsigned.ipa
rm -rf build/package "$ipa"
mkdir -p build/package/Payload

# An archive and no plain build, whose program would keep the paths of the files it was made from.
xcodebuild archive -project HighRaven.xcodeproj -scheme HighRaven -configuration Release \
    -destination 'generic/platform=iOS' -derivedDataPath build/DerivedData \
    -archivePath build/package/HighRaven.xcarchive -quiet \
    CODE_SIGNING_ALLOWED=NO DEVELOPMENT_TEAM= "${version_settings[@]}"

mv build/package/HighRaven.xcarchive/Products/Applications/HighRaven.app build/package/Payload/
(cd build/package && zip -qryX "../${ipa#build/}" Payload)
rm -rf build/package

bash check.sh "$ipa" "$VERSION"
echo "Built mobile/ios/$ipa"
