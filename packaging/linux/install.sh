#!/bin/sh
# Puts in place what the archive brought, in this folder: for the first time, or over the version
# that is here, also while it runs and sessions go on. It needs no administrator.
#
# The archive unpacks into new/, so that unpacking it touches nothing that is in use. What runs is
# stopped, the files are swapped and it is started again; the hooks keep their events meanwhile.
# The hook is replaced in one step, so a session always finds it.
#
# The archives of the collector and of the desktop both have this script. Before 0.6.0 a third one
# had Reporter, now a part of the collector: in a folder of its own beside this one, or in this one
# with the desktop.

set -eu
cd "$(dirname "$0")"
HERE=$(pwd)

say() { echo "$NAME: $*"; }
runs() { # <program>, from this folder or with its whole path
    case $1 in
    /*) wanted=$1 ;;
    *) wanted=$HERE/$1 ;;
    esac
    for process in /proc/[0-9]*; do
        [ "$(readlink "$process/exe" 2> /dev/null)" != "$wanted" ] || return 0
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

# Reporter of before 0.6.0: here, or in its own folder beside this one.
OLD=
for place in "$HERE" "$(dirname "$HERE")/highraven-reporter"; do
    [ -n "$OLD" ] || [ ! -x "$place/highraven-reporter" ] || OLD=$place/highraven-reporter
done

# What is to run again, also when this is cut short.
[ -e VERSION ] || rm -f was-running
for program in highraven highraven-collector-tray highraven-collector highraven-reporter-tray \
    ${OLD:+"$OLD"}; do
    if runs "$program"; then echo "${program##*/}" >> was-running; fi
done
[ ! -x highraven-reporter ] || echo before-0.6 >> was-running
ran() { grep -qx "$1" was-running 2> /dev/null; }
# Where the collector's own app of 0.4.0 ran or started at sign-in, the app of today goes on in its
# place now rather than at some later start: its first start makes this computer the primary.
settings=${XDG_CONFIG_HOME:-}
case "$settings" in
/*) ;;
*) settings=${HOME-}/.config ;; # the specification ignores a relative one
esac
if ran before-0.6 && { ran highraven-collector-tray ||
    [ -f "$settings/autostart/com.rangelreale.highraven.collector.desktop" ]; }; then
    echo two-apps >> was-running
fi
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
if [ -n "$OLD" ] && "$OLD" --version > /dev/null 2>&1; then # not with half of its libraries
    [ "$BEFORE" = interrupted ] || BEFORE=$("$OLD" status 2> /dev/null || true)
    # This also keeps the hooks from starting it.
    "$OLD" stop > /dev/null || not_stopped Reporter
    # As the new version starts it, a hook must not.
elif [ -e VERSION ] && [ "$BEFORE" != interrupted ]; then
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
rm -f highraven-reporter highraven-reporter-tray
say "version $(cat VERSION) is in $HERE"

[ ! -e install-desktop.sh ] || sh install-desktop.sh # the menu
# The hooks and the entry at sign-in of before 0.6.0 can name programs that are gone.
[ -z "$OLD" ] || ./highraven-collector renew || true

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
    elif ran two-apps; then
        # The headless one answers before the app starts, which then keeps it as the primary.
        if ran highraven-collector-tray || ran highraven-collector; then
            detached highraven-collector run storing
            for _ in $(seq 40); do
                ! ./highraven-collector status storing > /dev/null 2>&1 || break
                sleep 0.25
            done
        fi
        detached highraven-collector-tray
    elif ran highraven-reporter-tray || ran highraven-collector-tray; then
        detached highraven-collector-tray
    else
        case $BEFORE in
        "stopped on purpose"*)
            say "watching this computer's agents was stopped before, and stays so"
            if ran highraven-collector; then ./highraven-collector start storing; fi
            ;;
        *)
            if [ -n "$OLD" ] || ran highraven-reporter || ran highraven-collector; then
                ./highraven-collector start
            fi
            ;;
        esac
    fi
    ;;
esac
if [ -n "$OLD" ] && [ "$OLD" != "$HERE/highraven-reporter" ]; then
    echo "Reporter is a part of the collector now. Its hooks were moved here, so delete its folder:"
    echo "  rm -r $(dirname "$OLD")"
fi
if ran highraven; then detached highraven; fi
rm -f was-running
