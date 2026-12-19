#!/bin/sh
# Runs inside a clean container for check-archives.sh, with the archives in /archives. As root it
# installs the packages that docs/install.md names, and a user without rights does the rest.
set -u

headless_debian="libdbus-1-3 libgssapi-krb5-2 libssl3"
headless_fedora="dbus-libs krb5-libs openssl-libs"
desktop_debian="libegl1 libfontconfig1 libfreetype6 libgl1 libglib2.0-0 \
    libwayland-client0 libwayland-cursor0 libx11-xcb1 libxcb-randr0 libxcb-render0 libxcb-shape0 \
    libxcb-shm0 libxcb-sync1 libxcb-xfixes0 libxcb-xkb1 libxkbcommon-x11-0 libxkbcommon0"
desktop_fedora="fontconfig freetype glib2 libglvnd-egl libglvnd-glx \
    libwayland-client libwayland-cursor libX11-xcb libxcb libxkbcommon libxkbcommon-x11"

add_packages() {
    echo "packages: $*"
    if command -v apt-get > /dev/null; then
        [ -n "$(ls /var/lib/apt/lists 2> /dev/null)" ] ||
            apt-get -qq -o Acquire::Retries=5 update || return 1
        DEBIAN_FRONTEND=noninteractive apt-get -qq -o Acquire::Retries=5 install -y \
            --no-install-recommends "$@"
    else
        dnf -q install -y --setopt=install_weak_deps=False "$@"
    fi > /tmp/packages.log 2>&1 || {
        tail -5 /tmp/packages.log
        return 1
    }
}

if [ "${1:-}" = "" ]; then # root
    if command -v apt-get > /dev/null; then
        headless=$headless_debian
        # The last ones show windows with no screen.
        desktop="$desktop_debian xvfb weston x11-utils desktop-file-utils fonts-dejavu-core"
    else
        headless=$headless_fedora
        desktop=$desktop_fedora
    fi
    command -v su > /dev/null || add_packages util-linux || exit 1 # only to become the user
    useradd -m tester
    unproxied="unset http_proxy https_proxy"
    environment="LANG=C.UTF-8 HIGHRAVEN_NO_SYSTEM=1"
    failed=0
    # shellcheck disable=SC2086 # several packages
    add_packages $headless || exit 1
    su tester -c "$unproxied; $environment sh $0 headless" || failed=1
    # shellcheck disable=SC2086
    add_packages $desktop || exit 1
    su tester -c "$unproxied; $environment sh $0 desktop" || failed=1
    exit $failed
fi

# ---- As the user
failures=0
base=$(mktemp -d)
stop_all() {
    for process in /proc/[0-9]*; do
        case $(readlink "$process/exe" 2> /dev/null) in
        "$base"/*) kill "${process#/proc/}" 2> /dev/null ;;
        esac
    done
}
trap 'stop_all; rm -rf "${base:?}"' EXIT

is() { # <what> <is> <should be>
    if [ "$2" = "$3" ]; then
        echo "ok      $1"
    else
        echo "FAILED  $1: \"$2\", not \"$3\""
        failures=$((failures + 1))
    fi
}
works() { # <what> <command>...
    what=$1
    shift
    if said=$("$@" 2>&1); then
        echo "ok      $what"
    else
        echo "FAILED  $what: $said"
        failures=$((failures + 1))
    fi
}
until_true() { # <command>..., for 30 s at most
    tries=0
    until "$@" > /dev/null 2>&1; do
        tries=$((tries + 1))
        [ $tries -lt 150 ] || return 1
        sleep 0.2
    done
}
says() { # <pattern> <command>...
    pattern=$1
    shift
    "$@" 2>&1 | grep -q "$pattern"
}
unpack() { # <folder's name>, over what is there
    tar -xzf "$(ls /archives/"$1"-[0-9]*-linux-x64.tar.gz)" -C "$place"
}
no_spool() { [ -z "$(ls "$data"/spool/*.json 2> /dev/null)" ]; }
event() { # <hook> <session>
    printf '{"hook_event_name":"UserPromptSubmit","session_id":"%s","cwd":"/","prompt":"x"}' "$2" |
        "$1" --agent claude --data "$data"
}
# Every program and library finds all it needs. $2: what is left out.
check_libraries() {
    find "$1" -type f \( -name '*.so*' -o -perm -100 ! -name '*.sh' \) | while read -r file; do
        case "$file" in *"${2:-nothing}"*) continue ;; esac
        ldd "$file" 2>&1 | grep -E "not found|no version" | sed "s|^|$(basename "$file"): |"
    done > "$base/missing"
    is "$(basename "$1"): nothing is missing" "$(sort -u "$base/missing")" ""
    is "$(basename "$1"): no path of the build" \
        "$(grep -rlE '/highraven-build|/opt/qt|/opt/rh|/src/(src|apps|packaging)' "$1")" ""
}

place="$base/some place"
data="$base/data"
mkdir -p "$place"

if [ "$1" = headless ]; then
    for name in highraven-reporter highraven-collector; do
        works "$name unpacks" unpack $name
        is "$name: no Qt that draws" "$(find "$place/$name" -name '*Gui*' -o -name '*Widgets*')" ""
        check_libraries "$place/$name"
    done
    reporter="$place/highraven-reporter/highraven-reporter"
    hook="$place/highraven-reporter/highraven-hook"
    collector="$place/highraven-collector/highraven-collector"
    for program in "$reporter" "$hook" "$collector"; do
        works "$(basename "$program") --version" "$program" --version
    done

    "$collector" --data "$data" run > "$base/collector.log" 2>&1 &
    # It asks /healthz over HTTPS, and checks the key.
    works "the collector answers /healthz" until_true "$collector" --data "$data" status
    # With nothing listening the hook starts Reporter, which finds the collector beside it.
    # It is paired with none yet, so that event goes nowhere.
    works "the hook" event "$hook" before
    works "it started Reporter" until_true "$reporter" --data "$data" status
    works "Reporter found the collector" until_true says "reached, followed" \
        "$reporter" --data "$data" status
    works "the hook again" event "$hook" first
    works "its event is at the collector" until_true says "^1 sessions: 1 working" \
        "$collector" --data "$data" status

    # Unpacked over a Reporter that runs, though the steps say to stop it: what runs keeps its files.
    works "unpacks over a running Reporter" unpack highraven-reporter
    works "which goes on" event "$hook" second
    works "and reports" until_true says "^2 sessions" "$collector" --data "$data" status

    # The steps of an upgrade, while hooks come in. One that comes while its own file is replaced
    # cannot start, so those are counted.
    (
        runs=0
        while [ ! -f "$base/enough" ]; do
            runs=$((runs + 1))
            if event "$hook" "run-$runs" 2> /dev/null; then echo run; else echo failed; fi
            sleep 0.02
        done > "$base/hooks"
    ) &
    hooks=$!
    works "stops" "$reporter" --data "$data" stop
    works "unpacks over the stopped one" unpack highraven-reporter
    works "starts" "$reporter" --data "$data" start
    sleep 1
    touch "$base/enough"
    wait $hooks
    runs=$(grep -c run "$base/hooks")
    echo "        $runs hooks ran meanwhile, $(grep -c failed "$base/hooks") could not start"
    works "no event of theirs is lost" until_true says "^$((runs + 2)) sessions" \
        "$collector" --data "$data" status
    works "the spool is emptied" until_true no_spool

    works "stops Reporter" "$reporter" --data "$data" stop
    works "stops the collector" "$collector" --data "$data" stop
    is "the database is closed" "$(ls "$data"/collector/*-wal 2> /dev/null)" ""
else
    works "highraven unpacks" unpack highraven
    folder="$place/highraven"
    # The plugin for GNOME's own dialogs needs GTK 3, which is there wherever it is used.
    check_libraries "$folder" libqgtk3.so
    for name in highraven highraven-reporter-tray highraven-collector-tray highraven-reporter \
        highraven-collector highraven-hook; do
        works "$name --version" "$folder/$name" --version
    done
    export QT_QPA_PLATFORM=offscreen
    for name in highraven-collector-tray highraven-reporter-tray highraven; do
        "$folder/$name" --data "$data" > "$base/$name.log" 2>&1 &
    done
    works "the collector's app runs" until_true "$folder/highraven-collector" --data "$data" status
    works "Reporter's app runs and finds it" until_true says "reached, followed" \
        "$folder/highraven-reporter" --data "$data" status
    works "the hook" event "$folder/highraven-hook" first
    works "its event is at the collector" until_true says "^1 sessions: 1 working" \
        "$folder/highraven-collector" --data "$data" status
    works "High Raven ends when asked" "$folder/highraven" --data "$data" quit
    is "and complained of nothing" \
        "$(grep -iE "cannot|could not|no such|failed" "$base/highraven.log")" ""

    # On a screen: the window is there, and has the name of its .desktop file.
    if command -v Xvfb > /dev/null; then
        Xvfb :7 -screen 0 1280x800x24 > /dev/null 2>&1 &
        screen=$!
        export DISPLAY=:7
        works "X11 is there" until_true xprop -root
        QT_QPA_PLATFORM=xcb "$folder/highraven" --data "$base/x11" > "$base/x11.log" 2>&1 &
        works "X11: the window and its name" until_true \
            says '"highraven", "' xprop -name "High Raven (test: $base/x11)" WM_CLASS
        "$folder/highraven" --data "$base/x11" quit > /dev/null 2>&1 || cat "$base/x11.log"
        kill $screen
        unset DISPLAY
    fi
    if command -v weston > /dev/null; then
        export XDG_RUNTIME_DIR="$base/run"
        mkdir -m 700 "$XDG_RUNTIME_DIR"
        # The option's value is written in two ways, by version.
        case $(weston --version) in
        "weston 9"* | "weston 1"[01]*) backend="headless-backend.so" ;;
        *) backend=headless ;;
        esac
        weston --backend=$backend --socket=check > "$base/weston.log" 2>&1 &
        screen=$!
        works "Wayland is there" until_true test -S "$XDG_RUNTIME_DIR/check"
        WAYLAND_DISPLAY=check WAYLAND_DEBUG=1 QT_QPA_PLATFORM=wayland \
            "$folder/highraven" --data "$base/wayland" > "$base/wayland.log" 2>&1 &
        works "Wayland: the window has its name" until_true \
            grep -q 'set_app_id("highraven")' "$base/wayland.log"
        "$folder/highraven" --data "$base/wayland" quit > /dev/null 2>&1 ||
            tail -5 "$base/wayland.log"
        kill $screen
    fi

    # The menu of the desktop.
    export XDG_DATA_HOME="$base/share"
    works "adds itself to the menu" sh "$folder/install-desktop.sh"
    is "three programs" \
        "$(find "$XDG_DATA_HOME/applications" -name 'highraven*.desktop' | grep -c .)" 3
    is "their icons" "$(find "$XDG_DATA_HOME/icons" -name 'highraven*.png' | grep -c .)" 24
    is "the program's path" "$(grep '^Exec=' "$XDG_DATA_HOME/applications/highraven.desktop")" \
        "Exec=\"$folder/highraven\""
    if command -v desktop-file-validate > /dev/null; then
        works "valid" desktop-file-validate "$XDG_DATA_HOME"/applications/highraven*.desktop
    fi
    works "leaves the menu" sh "$folder/install-desktop.sh" --remove
    is "nothing is left" "$(find "$XDG_DATA_HOME" -name 'highraven*')" ""

    works "unpacks over running apps" unpack highraven
    works "stops Reporter" "$folder/highraven-reporter" --data "$data" stop
    works "stops the collector" "$folder/highraven-collector" --data "$data" stop
fi
[ $failures = 0 ]
