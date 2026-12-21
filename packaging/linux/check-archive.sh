#!/bin/bash
# Tries the finished archives in a fresh container of each distribution, as a user who is not root:
# installs the one of the headless Reporter, sends events through its hook to a collector over TLS,
# upgrades it while hooks come in, and removes it. Then the collector's and the desktop's, whose
# windows open on screens that nobody sees. Needs Docker, and changes nothing outside.
#
#   bash packaging/linux/check-archive.sh <folder with the archives> [<image>...]
#
# shellcheck disable=SC2012,SC2329 # plain file names; functions that works and until_true call

set -u

if [ "${1-}" != inside ]; then
    [ $# -ge 1 ] || { sed -n '2,7s/^# \{0,1\}//p' "$0"; exit 2; }
    here=$(cd "$(dirname "$0")" && pwd)
    archives=$(cd "$1" && pwd) || exit 2
    shift
    [ $# -gt 0 ] || set -- almalinux:9 ubuntu:22.04 ubuntu:24.04 ubuntu:26.04 \
        debian:12 debian:13 fedora:44 fedora:latest debian:11
    export MSYS_NO_PATHCONV=1 # or Git Bash changes the paths of the container
    container=hr-linuxpkg-check-$$
    trap 'docker rm -f "$container" > /dev/null 2>&1' EXIT
    inside() { # <user> <part>
        local proxy=() # for the packages, when one is set here
        [ "$1" != root ] || proxy=(-e http_proxy -e https_proxy)
        docker exec -u "$1" -e LC_ALL=C.UTF-8 ${proxy[@]+"${proxy[@]}"} "$container" \
            bash /usr/local/bin/check-archive inside "$image" "$2"
    }
    try() {
        docker run -d --init --platform linux/amd64 --name "$container" \
            -v "$here/check-archive.sh:/check.sh:ro" -v "$archives:/archives:ro" \
            "$image" sleep infinity > /dev/null &&
            # A copy that the user can read, whatever the rights outside.
            docker exec "$container" install -m 755 /check.sh /usr/local/bin/check-archive &&
            docker exec "$container" useradd -m -s /bin/bash me &&
            inside me before &&
            { [ "$image" = debian:11 ] || {
                inside root packages && inside me reporter && inside me collector &&
                    inside root desktop-packages && inside me desktop
            }; }
    }
    failed=""
    for image in "$@"; do
        echo "==== $image"
        try || failed="$failed $image"
        docker rm -f "$container" > /dev/null 2>&1
    done
    [ -z "$failed" ] || { echo "Failed on:$failed"; exit 1; }
    echo "All of it is right."
    exit 0
fi

# ---- Inside the container

IMAGE=$2
PART=$3
FAILURES=0
PLACE=/home/me/highraven-reporter
DATA=/home/me/.highraven
CLAUDE="/home/me/my claude" # with a space

is() { # <what> <is> <should be>
    if [ "$2" = "$3" ]; then
        echo "ok      $1"
    else
        echo "FAILED  $1: \"$2\", not \"$3\""
        FAILURES=$((FAILURES + 1))
    fi
}
works() { # <what> <command>...
    local what=$1 code
    shift
    "$@" > /tmp/out 2>&1
    code=$?
    is "$what" $code 0
    [ $code = 0 ] || sed 's/^/        /' /tmp/out
}
has() { # <what> <text> <should contain>
    case $2 in *"$3"*) is "$1" yes yes ;; *) is "$1" "$2" "...$3..." ;; esac
}
until_true() { # <command>...
    for _ in $(seq 150); do
        "$@" > /dev/null 2>&1 && return
        sleep 0.2
    done
    return 1
}
finish() {
    [ "$FAILURES" = 0 ] || echo "$FAILURES failed"
    exit "$((FAILURES > 0))"
}
unpack() { # [<name>]
    tar -xzf /archives/"${1:-highraven-reporter}"-[0-9]*-linux-x86_64.tar.gz -C /home/me
}
names() { ls "$@" | paste -sd ' '; }

# The packages that docs/install.md names. The last ones of the desktop show windows with no screen.
DEBIAN="libssl3 libgssapi-krb5-2 libdbus-1-3"
FEDORA="openssl-libs krb5-libs dbus-libs"
# shellcheck disable=SC1091 # the system's
if (. /etc/os-release && [ "$ID" = fedora ] && [ "$VERSION_ID" -ge 45 ]); then
    FEDORA="openssl3-libs krb5-libs dbus-libs"
fi
[ "$PART" != packages ] || [ ! -e /tmp/has-them-all ] || exit 0
if [ "$PART" = desktop-packages ]; then
    DEBIAN="libegl1 libfontconfig1 libfreetype6 libgl1 libglib2.0-0 libwayland-client0 \
        libwayland-cursor0 libx11-xcb1 libxcb-randr0 libxcb-render0 libxcb-shape0 libxcb-shm0 \
        libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxkbcommon-x11-0 libxkbcommon0 \
        xvfb weston x11-utils desktop-file-utils fonts-dejavu-core"
    FEDORA="fontconfig freetype glib2 libglvnd-egl libglvnd-glx libwayland-client \
        libwayland-cursor libX11-xcb libxcb libxkbcommon libxkbcommon-x11"
fi
case $PART in *packages)
    if command -v apt-get > /dev/null; then
        export DEBIAN_FRONTEND=noninteractive
        # shellcheck disable=SC2086 # several packages
        apt-get -o Acquire::Retries=5 update &&
            apt-get -o Acquire::Retries=5 install -y --no-install-recommends $DEBIAN
    else
        # shellcheck disable=SC2086
        dnf install -y --setopt=install_weak_deps=False $FEDORA
    fi > /var/log/packages-check 2>&1 || { tail -n 20 /var/log/packages-check; exit 1; }
    exit 0
    ;;
esac

export HOME=/home/me
cd /home/me || exit 1
if [ "$PART" = before ]; then
    touch /tmp/has-them-all
    for name in highraven-reporter highraven-collector highraven; do
        echo "== $name without the libraries of the system"
        unpack $name
        said=$(sh "/home/me/$name/install.sh" 2>&1)
        code=$?
        if [ "$IMAGE" = debian:11 ]; then
            is "too old a system: exit code" $code 1
            has "and it says so" "$said" "too old"
        elif [ $code != 0 ]; then
            has "it says which are missing" "$said" "libssl3"
        else
            echo "        this image has them all"
        fi
        [ $code = 0 ] || rm -f /tmp/has-them-all
        [ $code = 0 ] ||
            is "and changes nothing" "$(names "/home/me/$name")" "install.sh new uninstall.sh"
        rm -rf "/home/me/${name:?}" /home/me/.local
    done
    finish
fi

REPORTER=$PLACE/highraven-reporter
HOOK=$PLACE/highraven-hook
COLLECTOR=/home/me/collector/new/highraven-collector
# Neither ps nor pgrep is in every image.
reporter_pid() {
    local program
    for program in /proc/[0-9]*; do
        if tr '\0' ' ' 2> /dev/null < "$program/cmdline" | grep -q "^$REPORTER run"; then
            echo "${program#/proc/}"
        fi
    done 2> /dev/null
}
runs() { "$REPORTER" status; }
spooled() { find "$DATA/spool" -name '*.json' 2> /dev/null | wc -l; }
nothing_spooled() { [ "$(spooled)" = 0 ]; }
reached() { "$REPORTER" status | grep "reached, followed, 0 events waiting"; }
sent() { reached && ! "$REPORTER" status | grep "0 events waiting.*last sent never"; }
event() { # <session>
    printf '{"hook_event_name":"UserPromptSubmit","session_id":"%s","cwd":"/home/me","prompt":"x"}' \
        "$1" | "$HOOK" --agent claude
}

running() { # <program>, of any folder here: its process ids
    local program
    for program in /proc/[0-9]*; do
        case $(readlink "$program/exe" 2> /dev/null) in
        /home/me/*/"$1") echo "${program#/proc/}" ;;
        esac
    done
}
one_runs() { [ "$(running "$1" | grep -c .)" = 1 ]; }
another_runs() { one_runs "$1" && [ "$(running "$1")" != "$2" ]; }
none_runs() { [ -z "$(running "$1")" ]; }
# Every program, library and plugin finds all it needs. Alone, a library does not have the RPATH of
# the programs, so ldd is told of lib/; that the programs find it themselves shows when they run. The
# plugin for GNOME's own dialogs needs GTK 3, which is there wherever it is used.
missing() { # <folder>
    find "$1" -type f \( -name '*.so*' -o -perm -100 ! -name '*.sh' \) ! -name libqgtk3.so |
        LD_LIBRARY_PATH="$1/lib" xargs ldd 2>&1 | grep -E 'not found|no version' | sort -u
}
of_the_build() { grep -rlE '/work/(build|src|apps)|/opt/qt|/opt/rh|/src/(src|apps)' "$1"; }
has_sessions() { "$COLLECTOR" status | grep "^$1 sessions"; }
is_there() { "$COLLECTOR" status; }

if [ "$PART" = collector ]; then
    PLACE=/home/me/highraven-collector
    COLLECTOR=$PLACE/highraven-collector
    rm -rf "$DATA"
    echo "== The collector"
    unpack highraven-collector
    said=$(sh "$PLACE/install.sh" 2>&1)
    is "installs" $? 0
    has "and says what is left to do" "$said" "highraven-collector pair"
    is "what is there" "$(LC_ALL=C names "$PLACE")" "LICENSE VERSION highraven-collector \
highraven-collector.service install.sh lib licenses plugins uninstall.sh"
    is "no library is missing" "$(missing "$PLACE")" ""
    is "no path of the build" "$(of_the_build "$PLACE")" ""
    is "nothing that draws" "$(find "$PLACE" | grep -i -E 'gui|widgets|platforms|xcb')" ""
    is "it starts nothing by itself" "$(running highraven-collector)" ""
    "$COLLECTOR" run > /tmp/collector 2>&1 &
    works "runs, and answers /healthz" until_true is_there
    key=$(sha256sum "$DATA/collector/identity.pem")

    old=$(running highraven-collector)
    unpack highraven-collector
    is "unpacking changes nothing that runs" "$(running highraven-collector)" "$old"
    works "upgrades" sh "$PLACE/install.sh"
    works "and runs again" until_true another_runs highraven-collector "$old"
    works "and answers" until_true is_there
    is "as the same collector" "$(sha256sum "$DATA/collector/identity.pem")" "$key"

    # With a stand-in for systemd, which no container has: it starts the service again itself.
    mkdir -p /home/me/bin
    cat > /home/me/bin/systemctl <<-END
		#!/bin/sh
		echo "\$*" >> /tmp/systemctl
		[ "\$2" != start ] || "$COLLECTOR" run > /dev/null 2>&1 &
	END
    chmod 755 /home/me/bin/systemctl
    old=$(running highraven-collector)
    unpack highraven-collector
    works "upgrades as a service" env PATH="/home/me/bin:$PATH" sh "$PLACE/install.sh"
    has "which systemd starts" "$(cat /tmp/systemctl)" "--user start highraven-collector"
    works "and runs again" until_true another_runs highraven-collector "$old"

    works "and answers" until_true is_there
    works "stops" "$COLLECTOR" stop
    works "and has ended" until_true none_runs highraven-collector
    is "the database is closed" "$(ls "$DATA"/collector/*-wal 2> /dev/null)" ""
    unpack highraven-collector
    works "upgrades then too" sh "$PLACE/install.sh"
    sleep 1
    is "and leaves it stopped" "$(running highraven-collector)" ""
    unpack highraven-collector
    mv "$PLACE/new" "$PLACE/swapping"
    rm -rf "${PLACE:?}/lib"
    echo highraven-collector > "$PLACE/was-running"
    works "goes on after it was cut short" sh "$PLACE/install.sh"
    works "and starts what ran" until_true is_there
    works "removes" sh "$PLACE/uninstall.sh"
    is "nothing is left over" "$(ls "$PLACE" 2> /dev/null)$(running highraven-collector)" ""
    works "what it stored stays" test -f "$DATA/collector/identity.pem"
    finish
fi

if [ "$PART" = desktop ]; then
    PLACE=/home/me/highraven
    REPORTER=$PLACE/highraven-reporter
    HOOK=$PLACE/highraven-hook
    COLLECTOR=$PLACE/highraven-collector
    # The collector is the app's: it starts the headless one.
    APPS="highraven-collector highraven-reporter-tray highraven"
    SHARE=/home/me/.local/share
    rm -rf "$DATA" "$CLAUDE"
    echo "== The desktop"
    unpack highraven
    works "installs" sh "$PLACE/install.sh"
    is "no library is missing" "$(missing "$PLACE")" ""
    is "no path of the build" "$(of_the_build "$PLACE")" ""
    for name in $APPS highraven-reporter highraven-hook; do
        works "$name --version" "$PLACE/$name" --version
    done
    is "two programs in the menu" "$(find $SHARE/applications -name 'highraven*' | grep -c .)" 2
    is "with their icons" "$(find $SHARE/icons -name 'highraven*.png' | grep -c .)" 16
    is "and their place" "$(grep '^Exec=' $SHARE/applications/highraven.desktop)" \
        "Exec=\"$PLACE/highraven\""
    if command -v desktop-file-validate > /dev/null; then
        works "which are valid" desktop-file-validate $SHARE/applications/highraven*.desktop
    fi

    export QT_QPA_PLATFORM=offscreen
    # One that runs at the app's first start is this computer's primary from then on.
    "$PLACE/highraven-collector" run > /tmp/collector 2>&1 &
    works "the collector runs" until_true is_there
    "$PLACE/highraven-reporter-tray" > /tmp/reporter-tray 2>&1 &
    works "Reporter's app runs and finds it" until_true reached
    works "and keeps it as the primary" until_true \
        grep -q '"role": "primary"' "$DATA/collector/config.json"
    "$PLACE/highraven" > /tmp/ui 2>&1 &
    works "High Raven runs" until_true one_runs highraven
    works "the hook" event first
    works "its event is at the collector" until_true has_sessions 1
    for name in $APPS; do running "$name"; done > /tmp/old
    unpack highraven
    is "unpacking changes nothing that runs" "$(for name in $APPS; do running "$name"; done)" \
        "$(cat /tmp/old)"
    works "upgrades" sh "$PLACE/install.sh"
    for name in $APPS; do
        works "$name runs again" until_true another_runs "$name" "$(sed -n 1p /tmp/old)"
        sed -i 1d /tmp/old
    done
    works "with what it had" until_true has_sessions 1
    works "and Reporter finds the collector" until_true reached
    is "High Raven complained of nothing" \
        "$(grep -iE 'cannot|could not|no such|failed' /tmp/ui)" ""
    is "no headless Reporter beside them" "$(running highraven-reporter)" ""

    # On a screen: the window is there, and has the name of its .desktop file.
    if command -v Xvfb > /dev/null; then
        Xvfb :7 -screen 0 1280x800x24 > /dev/null 2>&1 &
        screen=$!
        export DISPLAY=:7
        works "X11 is there" until_true xprop -root
        QT_QPA_PLATFORM=xcb "$PLACE/highraven" --data /tmp/x11 > /tmp/x11.log 2>&1 &
        named() { xprop -name "High Raven (test: /tmp/x11)" WM_CLASS | grep '"highraven", "'; }
        works "X11: the window and its name" until_true named
        "$PLACE/highraven" --data /tmp/x11 quit > /dev/null 2>&1 || cat /tmp/x11.log
        kill $screen
        unset DISPLAY
    fi
    if command -v weston > /dev/null; then
        export XDG_RUNTIME_DIR=/tmp/run-me
        mkdir -m 700 $XDG_RUNTIME_DIR
        # The option's value is written in two ways, by version.
        case $(weston --version) in
        "weston 9"* | "weston 1"[01]*) backend=headless-backend.so ;;
        *) backend=headless ;;
        esac
        weston --backend=$backend --socket=check > /tmp/weston.log 2>&1 &
        screen=$!
        works "Wayland is there" until_true test -S $XDG_RUNTIME_DIR/check
        WAYLAND_DISPLAY=check WAYLAND_DEBUG=1 QT_QPA_PLATFORM=wayland \
            "$PLACE/highraven" --data /tmp/wayland > /tmp/wayland.log 2>&1 &
        works "Wayland: the window has its name" until_true \
            grep 'set_app_id("highraven")' /tmp/wayland.log
        "$PLACE/highraven" --data /tmp/wayland quit > /dev/null 2>&1 || tail -n 5 /tmp/wayland.log
        kill $screen
        unset XDG_RUNTIME_DIR
    fi

    works "removes" sh "$PLACE/uninstall.sh"
    is "nothing is left over" "$(ls "$PLACE" 2> /dev/null; find $SHARE -name 'highraven*')" ""
    for name in $APPS highraven-reporter highraven-collector; do
        works "$name has ended" until_true none_runs "$name"
    done
    works "what they stored stays" test -f "$DATA/reporter/collectors.json"

    # The collector had an app of its own, which ran and started at sign-in, while Reporter ran
    # without its app (docs/one-app.md, "From the two apps of today"). A copy of the headless
    # collector stands in for that app: install.sh stops either with the same command.
    echo "== From 0.4.0"
    AUTOSTART=/home/me/.config/autostart
    OLD=highraven-collector-tray
    rm -rf "$DATA" $AUTOSTART
    unpack highraven
    works "installs" sh "$PLACE/install.sh"
    cp "$COLLECTOR" "$PLACE/$OLD"
    mkdir -p $AUTOSTART
    entry=$AUTOSTART/com.rangelreale.highraven.collector.desktop
    printf '[Desktop Entry]\nType=Application\nName=High Raven Collector\nExec=%s\n' "$PLACE/$OLD" |
        tee $SHARE/applications/$OLD.desktop > "$entry"
    for icon in "$SHARE"/icons/hicolor/*/apps/highraven.png; do
        cp "$icon" "${icon%/*}/$OLD.png"
    done
    "$PLACE/$OLD" run > /tmp/old-collector 2>&1 &
    works "its collector's app runs" until_true is_there
    works "and Reporter" "$REPORTER" start
    works "which finds it" until_true reached
    key=$(sha256sum "$DATA/collector/identity.pem")
    unpack highraven
    works "upgrades" sh "$PLACE/install.sh"
    works "the collector runs in place of the old app" until_true one_runs highraven-collector
    works "and Reporter's app" until_true one_runs highraven-reporter-tray
    is "the old app has ended" "$(running $OLD)" ""
    is "and is gone, from the menu too" \
        "$(ls "$PLACE/$OLD" 2> /dev/null; find $SHARE -name "$OLD*")" ""
    works "the collector is the primary" until_true \
        grep -q '"role": "primary"' "$DATA/collector/config.json"
    is "with the same key" "$(sha256sum "$DATA/collector/identity.pem")" "$key"
    works "Reporter finds it" until_true reached
    works "with no headless Reporter beside the app" until_true none_runs highraven-reporter
    works "the old entry at sign-in is gone" until_true test ! -e "$entry"
    works "and Reporter's app starts at sign-in in its place" \
        test -f $AUTOSTART/com.rangelreale.highraven.reporter.desktop
    works "removes" sh "$PLACE/uninstall.sh"
    for name in $APPS highraven-reporter; do
        works "$name has ended" until_true none_runs "$name"
    done
    finish
fi

echo "== A first installation"
unpack
works "installs" sh "$PLACE/install.sh"
is "what is there" "$(LC_ALL=C names "$PLACE")" \
    "LICENSE VERSION highraven-hook highraven-reporter install.sh lib licenses plugins uninstall.sh"
is "the versions are one" "$("$REPORTER" --version) $("$HOOK" --version)" \
    "highraven-reporter $(cat "$PLACE/VERSION") highraven-hook $(cat "$PLACE/VERSION")"
is "it starts nothing by itself" "$(reporter_pid)" ""
is "no library is missing" "$(missing "$PLACE")" ""
is "nothing that draws, and no collector" \
    "$(find "$PLACE" | grep -i -E 'gui|widgets|platforms|xcb|collector|sql|httpserver')" ""
has "autostart says that there is nothing to start" "$("$REPORTER" autostart on 2>&1)" \
    "starts with the first session"
works "and makes no entry" test ! -e /home/me/.config/autostart

echo "== The hooks"
mkdir -p "$CLAUDE"
echo '{"model": "some-model"}' > "$CLAUDE/settings.json"
works "installs the hooks" "$REPORTER" install --dir "$CLAUDE"
works "writes the skill" "$REPORTER" skill --dir "$CLAUDE"
has "they run the hook from here" "$(cat "$CLAUDE/settings.json")" "$HOOK"
mkdir .codex && works "installs those of Codex" "$REPORTER" install --agent codex
has "which run it too" "$(cat .codex/*.json)" "$HOOK"
mkdir -p .gemini/config && echo '{"other": {"Stop": []}}' > .gemini/config/hooks.json
works "installs those of Antigravity" "$REPORTER" install --agent antigravity
has "which run it too" "$(cat .gemini/config/hooks.json)" "$HOOK"
works "a hook starts Reporter" event first
works "Reporter runs" until_true runs
works "and takes its event" until_true nothing_spooled
has "which is a session" "$("$REPORTER" status)" "1 sessions known"
works "stops" "$REPORTER" stop
works "a hook, after a stop on purpose" event second
is "spools, and does not start it" "$(spooled)$(reporter_pid)" 1
works "starts" "$REPORTER" start
works "and takes what was spooled" until_true nothing_spooled

echo "== A collector, over TLS"
mkdir /home/me/collector
tar -xzf /archives/highraven-collector-[0-9]*-linux-x86_64.tar.gz -C /home/me/collector \
    --strip-components=1
(umask 077 && mkdir -p "$DATA/collector" &&
    echo '{"listen": "localhost", "port": 0}' > "$DATA/collector/config.json")
"$COLLECTOR" run > /tmp/collector 2>&1 &
works "is found, paired and reached" until_true reached
event third
works "gets an event" until_true sent
loaded=$(awk '{ print $6 }' "/proc/$(reporter_pid)/maps" | grep '\.so' | sort -u)
has "Qt's TLS is from the archive" "$loaded" "$PLACE/plugins/tls/libqopensslbackend.so"
# On Fedora 45 Kerberos brings OpenSSL 4 as well.
is "OpenSSL 3 is the system's" \
    "$(echo "$loaded" | grep -E '/lib(ssl|crypto)\.so\.3' | grep -v -c "^$PLACE")" 2
is "Qt, ICU, GLib and Brotli are from the archive" \
    "$(echo "$loaded" | grep -E '/lib(Qt6|icu|glib|brotli)' | grep -v "^$PLACE")" ""
echo "        from the system: $(echo "$loaded" | grep -v "^$PLACE" | sed 's#.*/##' | paste -sd ' ')"

echo "== An upgrade, while hooks come in"
(
    count=0
    while [ ! -e /tmp/enough ]; do
        count=$((count + 1))
        said=$(event "busy$((count % 5))" 2>&1) || echo "exit code $?" >> /tmp/hook-errors
        [ -z "$said" ] || echo "said $said" >> /tmp/hook-errors
        echo "$count" > /tmp/hook-count
    done
) &
hooks=$!
until_true test -s /tmp/hook-count
for round in 1 2 3; do
    old=$(reporter_pid)
    unpack
    is "$round: unpacking changes nothing that runs" "$(reporter_pid)" "$old"
    works "$round: upgrades" sh "$PLACE/install.sh"
    works "$round: runs again" until_true runs
    now=$(reporter_pid)
    is "$round: one process" "$(echo "$now" | grep -c .)" 1
    works "$round: and a new one" test "$now" != "$old"
done
touch /tmp/enough
wait $hooks
is "$(cat /tmp/hook-count) hooks: none failed" "$(head -n 3 /tmp/hook-errors 2> /dev/null)" ""
works "the spool is emptied" until_true nothing_spooled
works "and the collector has all" until_true reached
works "stopped on purpose" "$REPORTER" stop
unpack
works "upgrades then too" sh "$PLACE/install.sh"
is "and leaves it stopped" "$(reporter_pid)" ""
works "starts again" "$REPORTER" start

echo "== An upgrade that is cut short"
unpack
mv "$PLACE/new" "$PLACE/swapping"
rm -rf "${PLACE:?}/lib"
works "goes on when started again" sh "$PLACE/install.sh"
works "and Reporter runs" until_true runs
is "nothing is left over" "$(find "$PLACE" -name 'old-*' -o -name new -o -name swapping)" ""

echo "== Removing"
echo mine > "$PLACE/mine.txt"
works "removes" sh "$PLACE/uninstall.sh"
is "only its own files" "$(names "$PLACE")" mine.txt
is "nothing runs" "$(reporter_pid)" ""
is "the hooks and the skill are out" "$(cat "$CLAUDE/settings.json" .codex/*.json .gemini/config/*.json \
    2> /dev/null |
    grep highraven-hook)$(
    find "$CLAUDE/skills" -name SKILL.md 2> /dev/null)" ""
has "the rest of the settings stays" "$(cat "$CLAUDE/settings.json")" some-model
has "and the other hooks of Antigravity" "$(cat .gemini/config/hooks.json)" '"other"'
works "what it stored stays" test -f "$DATA/reporter/collectors.json"
"$COLLECTOR" stop > /dev/null
finish
