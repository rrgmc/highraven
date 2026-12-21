#!/bin/sh
# Puts in place what the archive brought, in this folder: for the first time, or over the version
# that is here, also while it runs and sessions go on. It needs no administrator.
#
# The archive unpacks into new/, so that unpacking it touches nothing that is in use. What runs is
# stopped, the files are swapped and it is started again; the hooks keep their events meanwhile.
# The hook is replaced in one step, so a session always finds it.
#
# The archives of Reporter, of the collector and of the desktop all have this script.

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
    setsid "$HERE/$1" ${2+"$2"} > /dev/null 2>&1 < /dev/null &
}

# The archive: the program that only it has, or Reporter's.
NAME=highraven-reporter
for program in highraven-collector highraven; do
    for folder in new swapping; do
        [ ! -x "$folder/$program" ] || NAME=$program
    done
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
too_old() {
    if [ ! -x new/highraven-hook ]; then
        ERROR=$(ldd new/highraven-collector 2>&1 | grep -E 'version .GLIBC|not a dynamic')
    elif ERROR=$(new/highraven-hook --version 2>&1 > /dev/null); then
        return 1
    fi
}
lacks_libraries() {
    if [ -x new/highraven-reporter ] &&
        ! ERROR=$(new/highraven-reporter skill 2>&1 > /dev/null); then
        return 0
    fi
    for program in highraven-collector highraven; do
        if [ -x "new/$program" ] && ! ERROR=$("new/$program" --version 2>&1 > /dev/null); then
            return 0
        fi
    done
    return 1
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
# What is to run again, also when this is cut short. highraven-collector-tray is the collector's own
# app of 0.4.0, which is gone.
[ -e VERSION ] || rm -f was-running
for program in highraven highraven-collector-tray highraven-collector highraven-reporter-tray; do
    if runs "$program"; then echo "$program" >> was-running; fi
done
ran() { grep -qx "$1" was-running 2> /dev/null; }
# Where the collector's own app of 0.4.0 ran or started at sign-in, Reporter's app takes it over now
# rather than at some later start: its first start makes the collector the primary, takes the old
# entry at sign-in away and makes its own.
takes_over() {
    settings=${XDG_CONFIG_HOME:-}
    case "$settings" in
    /*) ;;
    *) settings=${HOME-}/.config ;; # the specification ignores a relative one
    esac
    [ -x highraven-reporter-tray ] && { ran highraven-collector-tray ||
        [ -f "$settings/autostart/com.rangelreale.highraven.collector.desktop" ]; }
}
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
if [ ! -x highraven-reporter ]; then
    BEFORE=none
    [ ! -e VERSION ] || BEFORE="without Reporter"
elif ./highraven-reporter --version > /dev/null 2>&1; then # not with half of its libraries
    [ "$BEFORE" = interrupted ] || BEFORE=$(./highraven-reporter status 2> /dev/null || true)
    # This also keeps the hooks from starting it.
    ./highraven-reporter stop > /dev/null || not_stopped Reporter
fi
if runs highraven-collector || runs highraven-collector-tray; then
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
rm -f highraven-collector-tray
say "version $(cat VERSION) is in $HERE"

[ ! -e install-desktop.sh ] || sh install-desktop.sh # the menu

# The collector first, as the others look for it. The headless one takes the place of the app of
# 0.4.0, and answers before Reporter's app starts, whose first start then keeps it as the primary.
if ran service; then
    systemctl --user start highraven-collector
elif ran highraven-collector-tray || ran highraven-collector; then
    detached highraven-collector run
    for _ in $(seq 40); do
        ! ./highraven-collector status > /dev/null 2>&1 || break
        sleep 0.25
    done
fi

case $BEFORE in
none)
    echo
    echo "What is left to do (docs/install.md):"
    case $NAME in
    highraven)
        echo "  start High Raven Reporter from the menu; on one computer choose Primary on the page"
        echo "    Collector of its settings"
        echo "  $HERE/highraven-reporter install --dir ~/.claude"
        echo "    # for others: install --agent codex, or install --agent antigravity"
        ;;
    highraven-collector)
        echo "  $HERE/highraven-collector run, or the service of systemd"
        echo "  $HERE/highraven-collector pair"
        ;;
    *)
        echo "  in WSL, first a name of its own: \"machine\" in ~/.highraven/reporter/config.json"
        echo "  $HERE/highraven-reporter start"
        echo "  $HERE/highraven-reporter pair"
        echo "  $HERE/highraven-reporter install --dir ~/.claude"
        echo "    # for others: install --agent codex, or install --agent antigravity"
        ;;
    esac
    ;;
"stopped on purpose"*)
    say "Reporter was stopped before, and stays so"
    ;;
*)
    if [ -x highraven-reporter ]; then
        # A hook that got no answer in time can have started the old one again just before the stop.
        ./highraven-reporter stop > /dev/null
        if ran highraven-reporter-tray || takes_over; then
            detached highraven-reporter-tray
        else
            ./highraven-reporter start
        fi
    fi
    ;;
esac
if ran highraven; then detached highraven; fi
rm -f was-running
