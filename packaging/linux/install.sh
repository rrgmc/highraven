#!/bin/sh
# Puts in place what the archive brought, in this folder: for the first time, or over the version
# that is here, also while it runs and sessions go on. It needs no administrator.
#
# The archive unpacks into new/, so that unpacking it touches nothing that is in use. What runs is
# stopped, the files are swapped and it is started again; the hooks keep their events meanwhile.
# The hook is replaced in one step, so a session always finds it.
#
# The archives of the collector and of the desktop both have this script.

set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

say() { echo "$NAME: $*"; }
runs() { # <program>, from this folder
    for process in /proc/[0-9]*; do
        [ "$(readlink "$process/exe" 2> /dev/null)" != "$HERE/$1" ] || return 0
    done
    return 1
}
detached() { # <program> [<argument>...]
    program=$1
    shift
    setsid "$HERE/$program" "$@" > /dev/null 2>&1 < /dev/null &
}

# The archive: only the desktop's has the UI.
NAME=highraven-collector
for folder in new swapping; do
    [ ! -x "$folder/highraven" ] || NAME=highraven
done

if [ ! -d new ] && [ ! -d swapping ]; then
    say "nothing to install: unpack the archive again"
    exit 1
fi

# Before anything is touched: does the new version start here? The hook needs only glibc and the
# compiler's library. The commands of the others only print, but need all that the programs do, TLS
# included.
refuse() {
    say "version $(cat new/VERSION) does not start here, so nothing was changed:"
    echo "$ERROR"
}
too_old() { ! ERROR=$(new/highraven-hook --version 2>&1 > /dev/null); }
lacks_libraries() {
    ! ERROR=$(new/highraven-collector skill 2>&1 > /dev/null) ||
        { [ -x new/highraven ] && ! ERROR=$(new/highraven --version 2>&1 > /dev/null); }
}
if [ -d new ]; then
    if too_old; then
        refuse
        echo "This system is too old, or not of the kind x86-64. It needs glibc 2.34, as in Ubuntu 22.04,"
        echo "Debian 12 and RHEL 9."
        exit 1
    fi
    if lacks_libraries; then
        refuse
        echo "Some libraries of the system may be missing. As an administrator:"
        echo "  Ubuntu, Debian:  apt install libssl3 libgssapi-krb5-2 libdbus-1-3"
        echo "  RHEL, Fedora:    dnf install openssl-libs krb5-libs dbus-libs"
        echo "  Fedora 45 on:    dnf install openssl3-libs krb5-libs dbus-libs"
        [ "$NAME" != highraven ] || echo "and what docs/install.md names for a desktop."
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

# What is to run again, also when this is cut short.
[ -e VERSION ] || rm -f was-running
for program in highraven highraven-collector-tray highraven-collector; do
    if runs "$program"; then echo "$program" >> was-running; fi
done
ran() { grep -qx "$1" was-running 2> /dev/null; }
# The collector as a service of systemd, which has to start it again itself.
if runs highraven-collector &&
    systemctl --user is-active --quiet highraven-collector 2> /dev/null; then
    echo service >> was-running
fi

not_stopped() { # <program>
    mv swapping new
    say "$1 could not be stopped, so no file was changed"
    exit 1
}
if [ -x highraven ] && runs highraven; then
    ./highraven quit > /dev/null || not_stopped "High Raven"
fi
if [ -e VERSION ] && [ "$BEFORE" != interrupted ]; then
    BEFORE=$(./highraven-collector status watching 2> /dev/null || true)
fi
if { runs highraven-collector || runs highraven-collector-tray; } &&
    ./highraven-collector --version > /dev/null 2>&1; then # not with half of its libraries
    ./highraven-collector stop > /dev/null || not_stopped "the collector"
fi

for what in lib plugins licenses share; do
    [ -e "swapping/$what" ] || continue
    rm -rf "old-$what"
    [ ! -e "$what" ] || mv "$what" "old-$what"
    mv "swapping/$what" "$what"
    rm -rf "old-$what"
done
for what in swapping/*; do
    [ ! -f "$what" ] || mv -f "$what" "${what#swapping/}"
done
rm -rf swapping
say "version $(cat VERSION) is in $HERE"

[ ! -e install-desktop.sh ] || sh install-desktop.sh # the menu

case $BEFORE in
none)
    echo
    echo "What is left to do (docs/install.md):"
    if [ "$NAME" = highraven ]; then
        echo "  start High Raven Collector from the menu; on one computer choose Primary on the page"
        echo "    Role of its settings"
        echo "  $HERE/highraven-collector install --dir ~/.claude"
        echo "    # for others: install --agent codex, or install --agent antigravity"
    else
        echo "on a server that keeps the sessions of your computers:"
        echo "  $HERE/highraven-collector run, or the service of systemd"
        echo "  $HERE/highraven-collector pair"
        echo "on a computer with agents, whose sessions go there:"
        echo "  in WSL, first a name of its own: \"machine\" in ~/.highraven/watcher/config.json"
        echo "  $HERE/highraven-collector role off"
        echo "  $HERE/highraven-collector install --dir ~/.claude"
        echo "    # for others: install --agent codex, or install --agent antigravity"
        echo "  $HERE/highraven-collector connect"
        echo "  $HERE/highraven-collector start"
    fi
    ;;
*)
    if ran service; then
        systemctl --user start highraven-collector
    elif ran highraven-collector-tray; then
        detached highraven-collector-tray
    else
        case $BEFORE in
        "stopped on purpose"*)
            say "watching this computer's agents was stopped before, and stays so"
            if ran highraven-collector; then ./highraven-collector start storing; fi
            ;;
        *)
            if ran highraven-collector; then ./highraven-collector start; fi
            ;;
        esac
    fi
    ;;
esac
if ran highraven; then detached highraven; fi
rm -f was-running
