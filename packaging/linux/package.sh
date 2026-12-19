#!/bin/sh
# Runs inside the container of packaging/linux/Dockerfile, with the repository at /src and a folder
# for the result at /out: builds and tests High Raven, and makes the archive of the headless
# Reporter. In /out/check it leaves the collector that check-archive.sh wants.
set -eu

umask 022
sh /src/tools/linux/check.sh linux

cd /work
VERSION=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/linux/CMakeCache.txt)
ROOT=$(mktemp -d)
FOLDER=$ROOT/highraven-reporter # without the version: the hooks hold this path
NEW=$FOLDER/new                 # install.sh says why
mkdir "$FOLDER"
cmake --install build/linux --config Release --component reporter --strip --prefix "$NEW"
# An empty entry would mean the current folder, which is the session's: its files are not ours to load.
if readelf -d "$NEW/highraven-hook" | grep -E 'RPATH|RUNPATH'; then
    echo "highraven-hook must load only the system's libraries" >&2
    exit 1
fi
echo "$VERSION" > "$NEW/VERSION"
cp packaging/linux/install.sh packaging/linux/uninstall.sh "$FOLDER/"
chmod 755 "$FOLDER"/*.sh
# The licences of the libraries that came from this system, and of ICU, which came with Qt.
for library in "$NEW"/lib/*; do
    case $library in
    */libQt6* | */libicu*) ;;
    *) rpm -qf --qf '%{NAME}\n' "/usr/lib64/$(basename "$library")" ;;
    esac
done > "$ROOT/packages"
echo libicu >> "$ROOT/packages"
sort -u "$ROOT/packages" | while read -r package; do
    mkdir "$NEW/licenses/$package"
    rpm -q --licensefiles "$package" | while read -r file; do
        cp "$file" "$NEW/licenses/$package/"
    done
    if rmdir "$NEW/licenses/$package" 2> /dev/null; then # it is empty
        echo "$package has no licence to bring" >&2
        exit 1
    fi
done

mkdir -p /out/check
ARCHIVE=highraven-reporter-$VERSION-linux-x86_64.tar.gz
tar -C "$ROOT" --owner=0 --group=0 --numeric-owner --sort=name -cf - highraven-reporter |
    gzip -9n > "/out/$ARCHIVE"
cmake --install build/linux --config Release --component collector --strip --prefix "$ROOT/collector"
tar -C "$ROOT" -czf /out/check/collector.tar.gz collector
ls -l "/out/$ARCHIVE"
