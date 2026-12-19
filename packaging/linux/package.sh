#!/bin/sh
# Runs inside the container of packaging/linux/Dockerfile, with the repository at /src and a folder
# for the result at /out: builds and tests High Raven, and makes the archives of the headless
# Reporter, the headless collector, and the desktop with every program.
set -eu

umask 022
sh /src/tools/linux/check.sh linux

cd /work
cmake --build --preset linux --target highraven_linux_icons
VERSION=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' build/linux/CMakeCache.txt)
ROOT=$(mktemp -d)

# The licences of the libraries that came from this system, and of ICU, which came with Qt.
add_licences() { # <folder>
    for library in "$1"/lib/*; do
        case $library in
        */libQt6* | */libicu*) ;;
        *) rpm -qf --qf '%{NAME}\n' "/usr/lib64/$(basename "$library")" ;;
        esac
    done > "$ROOT/packages"
    echo libicu >> "$ROOT/packages"
    sort -u "$ROOT/packages" | while read -r package; do
        mkdir "$1/licenses/$package"
        rpm -q --licensefiles "$package" | while read -r file; do
            cp "$file" "$1/licenses/$package/"
        done
        # Some packages come without theirs.
        if [ -e "packaging/linux/licenses/$package.txt" ]; then
            cp "packaging/linux/licenses/$package.txt" "$1/licenses/$package/"
        fi
        if rmdir "$1/licenses/$package" 2> /dev/null; then # it is empty
            echo "$package has no licence to bring" >&2
            exit 1
        fi
    done
}

make_archive() { # <component> <folder>, without the version: the hooks and the menu hold this path
    new=$ROOT/$2/new # install.sh says why
    mkdir "$ROOT/$2"
    cmake --install build/linux --config Release --component "$1" --strip --prefix "$new"
    # An empty entry would mean the current folder, which is the session's: its files are not ours
    # to load.
    if [ -e "$new/highraven-hook" ] &&
        readelf -d "$new/highraven-hook" | grep -E 'RPATH|RUNPATH'; then
        echo "highraven-hook must load only the system's libraries" >&2
        exit 1
    fi
    echo "$VERSION" > "$new/VERSION"
    cp packaging/linux/install.sh packaging/linux/uninstall.sh "$ROOT/$2/"
    chmod 755 "$ROOT/$2"/*.sh
    add_licences "$new"
    tar -C "$ROOT" --owner=0 --group=0 --numeric-owner --sort=name -cf - "$2" |
        gzip -9n > "/out/$2-$VERSION-linux-x86_64.tar.gz"
}

make_archive reporter highraven-reporter
make_archive collector highraven-collector
make_archive desktop highraven
ls -l /out
