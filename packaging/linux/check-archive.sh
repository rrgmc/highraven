#!/bin/bash
# Tries the finished archive of the headless Reporter in a fresh container of each distribution, as
# a user who is not root: installs it, sends events through its hook to a collector over TLS,
# upgrades it while hooks come in, and removes it. Needs Docker, and changes nothing outside.
#
#   bash packaging/linux/check-archive.sh <archive> <collector> [<image>...]
#
# package.sh makes both files: the archive, and check/collector.tar.gz.
#
# shellcheck disable=SC2012,SC2329 # plain file names; functions that works and until_true call

set -u

if [ "${1-}" != inside ]; then
    [ $# -ge 2 ] || { sed -n '2,9s/^# \{0,1\}//p' "$0"; exit 2; }
    here=$(cd "$(dirname "$0")" && pwd)
    archive=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
    collector=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
    shift 2
    [ $# -gt 0 ] || set -- almalinux:9 ubuntu:22.04 ubuntu:24.04 ubuntu:26.04 \
        debian:12 debian:13 fedora:44 fedora:latest debian:11
    export MSYS_NO_PATHCONV=1 # or Git Bash changes the paths of the container
    container=hr-linuxpkg-check-$$
    trap 'docker rm -f "$container" > /dev/null 2>&1' EXIT
    inside() { # <user> <part>
        docker exec -u "$1" -e LC_ALL=C.UTF-8 "$container" \
            bash /usr/local/bin/check-archive inside "$image" "$2"
    }
    try() {
        docker run -d --init --platform linux/amd64 --name "$container" \
            -v "$here/check-archive.sh:/check.sh:ro" -v "$archive:/archive.tar.gz:ro" \
            -v "$collector:/collector.tar.gz:ro" "$image" sleep infinity > /dev/null &&
            # A copy that the user can read, whatever the rights outside.
            docker exec "$container" install -m 755 /check.sh /usr/local/bin/check-archive &&
            docker exec "$container" useradd -m -s /bin/bash me &&
            inside me before &&
            { [ "$image" = debian:11 ] || { inside root packages && inside me all; }; }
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
unpack() { tar -xzf /archive.tar.gz -C /home/me; }
names() { ls "$@" | paste -sd ' '; }

if [ "$PART" = packages ]; then # as docs/install.md says
    [ ! -e /tmp/has-them-all ] || exit 0
    if command -v apt-get > /dev/null; then
        export DEBIAN_FRONTEND=noninteractive
        apt-get update && apt-get install -y --no-install-recommends \
            libssl3 libgssapi-krb5-2 libdbus-1-3
    else
        openssl="openssl-libs"
        # shellcheck disable=SC1091 # the system's
        . /etc/os-release
        [ "$ID" != fedora ] || [ "$VERSION_ID" -lt 45 ] || openssl=openssl3-libs
        dnf install -y --setopt=install_weak_deps=False "$openssl" krb5-libs dbus-libs
    fi > /var/log/packages-check 2>&1 || { cat /var/log/packages-check; exit 1; }
    exit 0
fi

export HOME=/home/me
cd /home/me || exit 1
if [ "$PART" = before ]; then
    echo "== Without the libraries of the system"
    unpack
    said=$(sh "$PLACE/install.sh" 2>&1)
    code=$?
    if [ "$IMAGE" = debian:11 ]; then
        is "too old a system: exit code" $code 1
        has "and it says so" "$said" "too old"
    elif [ $code != 0 ]; then
        has "it says which are missing" "$said" "libssl3"
    else
        echo "        this image has them all"
        touch /tmp/has-them-all
    fi
    [ $code = 0 ] || is "and changes nothing" "$(names "$PLACE")" "install.sh new uninstall.sh"
    rm -rf /home/me/highraven-reporter
    finish
fi

REPORTER=$PLACE/highraven-reporter
HOOK=$PLACE/highraven-hook
COLLECTOR=/home/me/collector/highraven-collector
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

echo "== A first installation"
unpack
works "installs" sh "$PLACE/install.sh"
is "what is there" "$(LC_ALL=C names "$PLACE")" \
    "LICENSE VERSION highraven-hook highraven-reporter install.sh lib licenses plugins uninstall.sh"
is "the versions are one" "$("$REPORTER" --version) $("$HOOK" --version)" \
    "highraven-reporter $(cat "$PLACE/VERSION") highraven-hook $(cat "$PLACE/VERSION")"
is "it starts nothing by itself" "$(reporter_pid)" ""
# The TLS plugin finds its own through Reporter, which shows below, when it runs.
is "no library is missing" "$(ldd "$REPORTER" "$HOOK" 2>&1 | grep 'not found')" ""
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
tar -xzf /collector.tar.gz -C /home/me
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
is "the hooks and the skill are out" "$(cat "$CLAUDE/settings.json" .codex/*.json 2> /dev/null |
    grep highraven-hook)$(
    find "$CLAUDE/skills" -name SKILL.md 2> /dev/null)" ""
has "the rest of the settings stays" "$(cat "$CLAUDE/settings.json")" some-model
works "what it stored stays" test -f "$DATA/reporter/collectors.json"
"$COLLECTOR" stop > /dev/null
finish
