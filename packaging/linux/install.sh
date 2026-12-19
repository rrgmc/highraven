#!/bin/sh
# Puts in place what the archive brought, in this folder: for the first time, or over the version
# that is here, also while it runs and sessions go on. It needs no administrator.
#
# The archive unpacks into new/, so that unpacking it touches nothing that is in use. Reporter is
# stopped, the files are swapped and it is started again; the hooks keep their events meanwhile.
# The hook is replaced in one step, so a session always finds it.

set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

say() { echo "highraven-reporter: $*"; }

if [ ! -d new ] && [ ! -d swapping ]; then
    say "nothing to install: unpack the archive again"
    exit 1
fi

# Before anything is touched: does the new version start here? The hook needs only glibc and the
# compiler's library. The command of Reporter only prints, but needs all that Reporter does, TLS
# included.
refuse() {
    say "version $(cat new/VERSION) does not start here, so nothing was changed:"
    echo "$ERROR"
}
if [ -d new ]; then
    if ! ERROR=$(new/highraven-hook --version 2>&1 > /dev/null); then
        refuse
        echo "This system is too old, or not of the kind x86-64. It needs glibc 2.34, as in Ubuntu 22.04,"
        echo "Debian 12 and RHEL 9."
        exit 1
    fi
    if ! ERROR=$(new/highraven-reporter skill 2>&1 > /dev/null); then
        refuse
        echo "Some libraries of the system may be missing. As an administrator:"
        echo "  Ubuntu, Debian:  apt install libssl3 libgssapi-krb5-2 libdbus-1-3"
        echo "  RHEL, Fedora:    dnf install openssl-libs krb5-libs dbus-libs"
        echo "  Fedora 45 on:    dnf install openssl3-libs krb5-libs dbus-libs"
        exit 1
    fi
fi

# From here on swapping/ says that an installation has begun. One that was cut short goes on from
# what it left there, unless the archive was unpacked again.
BEFORE=none
[ ! -d swapping ] || BEFORE=interrupted
if [ -d new ]; then
    rm -rf swapping
    mv new swapping
fi
if [ ! -x highraven-reporter ]; then
    BEFORE=none
elif ./highraven-reporter --version > /dev/null 2>&1; then # not with half of its libraries
    [ "$BEFORE" = interrupted ] || BEFORE=$(./highraven-reporter status 2> /dev/null || true)
    # This also keeps the hooks from starting it.
    if ! ./highraven-reporter stop > /dev/null; then
        mv swapping new
        say "Reporter could not be stopped, so nothing was changed"
        exit 1
    fi
fi

for what in lib plugins licenses; do
    [ -e "swapping/$what" ] || continue
    rm -rf "old-$what"
    [ ! -e "$what" ] || mv "$what" "old-$what"
    mv "swapping/$what" "$what"
    rm -rf "old-$what"
done
for what in LICENSE highraven-reporter highraven-hook VERSION; do
    [ ! -e "swapping/$what" ] || mv -f "swapping/$what" "$what"
done
rm -rf swapping
say "version $(cat VERSION) is in $HERE"

case $BEFORE in
none)
    echo
    echo "What is left to do (docs/install.md):"
    echo "  in WSL, first a name of its own: \"machine\" in ~/.highraven/reporter/config.json"
    echo "  $HERE/highraven-reporter start"
    echo "  $HERE/highraven-reporter pair"
    echo "  $HERE/highraven-reporter install --dir ~/.claude    # Codex: install --agent codex"
    ;;
"stopped on purpose"*)
    say "Reporter was stopped before, and stays so"
    ;;
*)
    # A hook that got no answer in time can have started the old one again just before the stop.
    ./highraven-reporter stop > /dev/null
    ./highraven-reporter start
    ;;
esac
