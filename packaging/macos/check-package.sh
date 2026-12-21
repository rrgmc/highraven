#!/bin/bash
# Tries a finished installer without installing it: what is in it, what it offers, and its scripts,
# on stand-ins for the apps in a temporary folder. Needs no root, shows no window, and leaves the
# installed copy and the user's settings alone.
#
#   bash packaging/macos/check-package.sh <installer>

set -u
PACKAGE=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
BASE=$(mktemp -d)
export BASE
APPS="$BASE/Applications"
SUPPORT="$BASE/Library/Application Support/High Raven"
ID=com.rangelreale.highraven
FAILURES=0
trap 'pkill -f "^$BASE/"; rm -rf "${BASE:?}"' EXIT

is() { # <what> <is> <should be>
    if [ "$2" = "$3" ]; then
        echo "ok      $1"
    else
        echo "FAILED  $1: \"$2\", not \"$3\""
        FAILURES=$((FAILURES + 1))
    fi
}
works() { # <what> <command>...
    local what=$1
    shift
    "$@" > /dev/null 2>&1
    is "$what" $? 0
}
lines() { paste -sd ' ' -; }

echo "== What is in it"
pkgutil --expand-full "$PACKAGE" "$BASE/full"
pkgutil --expand "$PACKAGE" "$BASE/parts" # with its payloads packed, for making it again
cd "$BASE/full" || exit 1
is "components" "$(ls -d ./*.pkg | lines)" \
    "./finish.pkg ./main.pkg ./start-reporter.pkg ./start-ui.pkg"
for app in main.pkg/"High Raven" main.pkg/"High Raven Reporter"; do
    bundle="${app%%/*}/Payload/Applications/${app#*/}.app"
    works "${app#*/}: signature" codesign --verify --deep --strict "$bundle"
    for program in "$bundle"/Contents/MacOS/*; do
        is "$(basename "$program"): architectures" "$(lipo -archs "$program" | xargs)" "x86_64 arm64"
    done
done
works "Reporter's app has the collector" \
    test -x "main.pkg/Payload/Applications/High Raven Reporter.app/Contents/MacOS/highraven-collector"
for part in main; do
    is "$part: stays in Applications" "$(sed -n '/<relocate>/,/<\/relocate>/p' $part.pkg/PackageInfo)" ""
    is "$part: owner" "$(lsbom -p UG "$BASE/parts/$part.pkg/Bom" | sort -u | tr '\t' ':')" "root:wheel"
    # Root owns it, so the user needs the permissions of the others: to read, and to run what root can.
    is "$part: for every user" "$(lsbom -p mf "$BASE/parts/$part.pkg/Bom" |
        awk '$1 !~ /^12/ && $1 !~ /(755|644)$/' | head -n 3)" ""
done
works "uninstaller" test -x \
    "main.pkg/Payload/Library/Application Support/High Raven/Uninstall High Raven.command"
for script in ./*.pkg/Scripts/*install; do works "$script" test -x "$script"; done
is "nothing is filled in too late" "$(grep -c '@[A-Z]*@' Distribution)" 0

echo "== What it offers: selected, visible, enabled"
offers() { # <folder with the apps that are there> <choice>
    if [ ! -f "$1.pkg" ]; then
        sed -i '' "s#'[^']*/'#'$1/'#" "$BASE/parts/Distribution"
        pkgutil --flatten "$BASE/parts" "$1.pkg"
        installer -pkg "$1.pkg" -target / -showChoicesXML > "$1.plist"
    fi
    local at=0 key
    while key=$(plutil -extract "0.childItems.$at.choiceIdentifier" raw "$1.plist" 2> /dev/null); do
        if [ "$key" = "$2" ]; then
            for key in Selected Visible Enabled; do
                plutil -extract "0.childItems.$at.choiceIs$key" raw "$1.plist"
            done | lines
        fi
        at=$((at + 1))
    done
}
mkdir -p "$BASE/new" "$BASE/both/High Raven Reporter.app" "$BASE/both/High Raven Collector.app"
while read -r where choice wanted; do
    is "$where: $choice" "$(offers "$BASE/$where" "$choice")" "$wanted"
done << 'END'
new main 1 true false
new startui 1 true true
new startreporter 1 true true
new finish 1 false true
both startui 0 false true
both startreporter 0 false true
both finish 1 false true
END

# The scripts and the uninstaller, with folders of ours, and commands of ours before the system's.
mkdir -p "$BASE/bin" "$BASE/scripts"
for file in */Scripts/* "main.pkg/Payload/Library/Application Support/High Raven"/*.command; do
    case $file in *.command) to=uninstall ;; *) to=${file/.pkg\/Scripts/} ;; esac
    mkdir -p "$(dirname "$BASE/scripts/$to")"
    sed -e "s#/Applications#$APPS#g" -e "s#/Library/Application Support#$BASE&#g" \
        "$file" > "$BASE/scripts/$to"
done
cat > "$BASE/bin/stat" << 'END'
cat "$BASE/console"
END
cat > "$BASE/bin/launchctl" << 'END'
[ "$1" != asuser ] || { shift 2; exec "$@"; }
echo "$*" >> "$BASE/log"
[ -f "$BASE/has-job" ] && "$BASE/bin/begin" "$BASE/Applications/High Raven Reporter.app"
END
cat > "$BASE/bin/sudo" << 'END'
case $1 in
-v) [ ! -f "$BASE/refuses" ] ;;
-u) shift 3; "$@" ;;
*) "$@" ;;
esac
END
cat > "$BASE/bin/open" << 'END'
echo "open $(basename "$1")" >> "$BASE/log"
# One that runs only shows its window. The headless collector in Reporter's app is not the app.
for program in "$1"/Contents/MacOS/*; do main=$program; done
pgrep -f "^$main( |\$)" > /dev/null || "$BASE/bin/begin" "$1"
END
cat > "$BASE/bin/pkgutil" << 'END'
if [ "$1" = --pkgs ]; then
    printf '%s\n' com.example.other com.rangelreale.highraven.main
    [ ! -f "$BASE/old-receipts" ] ||
        printf '%s\n' com.rangelreale.highraven.collector com.rangelreale.highraven.startcollector
else
    echo "$*" >> "$BASE/log"
fi
END
cat > "$BASE/bin/dscl" << 'END'
echo "NFSHomeDirectory: $BASE/home"
END
cat > "$BASE/bin/begin" << 'END'
# An app, under the name that the system gives a started one.
for program in "$1"/Contents/MacOS/*; do main=$program; done # highraven, or the one with -tray
(exec -a "$main" sleep 600) > /dev/null 2>&1 &
until pgrep -f "^$main" > /dev/null; do sleep 0.1; done
END
cat > "$BASE/program" << 'END'
#!/bin/bash
echo "$(basename "$0") $*" >> "$BASE/log"
[ "${TMPDIR-}" != "$BASE/roots" ] || exit 1 # it would not find the running one
case "$*" in
stop | quit) [ -f "$BASE/stubborn" ] || pkill -f "^$(dirname "$0")/" ;;
"autostart on") "$BASE/bin/begin" "${0%/Contents/*}" ;;
run) exec -a "$0" sleep 600 ;; # the headless collector
uninstall) [ ! -f "$BASE/keeps-hooks" ] ;;
esac
exit
END
for file in "$BASE/bin"/*; do
    sed -i '' '1s/^/#!\/bin\/bash\'$'\n''/' "$file"
done
chmod -R 755 "$BASE/bin" "$BASE/scripts" "$BASE/program"

NAMES=("High Raven" "High Raven Reporter")
put() { # <folder>: the two apps, Reporter's with the collector
    local app
    for app in "${NAMES[@]}"; do mkdir -p "$1/$app.app/Contents/MacOS"; done
    cp "$BASE/program" "$1/High Raven.app/Contents/MacOS/highraven"
    for program in highraven-collector highraven-reporter highraven-reporter-tray; do
        cp "$BASE/program" "$1/High Raven Reporter.app/Contents/MacOS/$program"
    done
}
put_old() { # <folder>: the collector's own app of 0.4.0
    mkdir -p "$1/High Raven Collector.app/Contents/MacOS"
    for program in highraven-collector highraven-collector-tray; do
        cp "$BASE/program" "$1/High Raven Collector.app/Contents/MacOS/$program"
    done
}
# Begins a case: nothing runs, and nothing is there.
clean() {
    pkill -f "^$BASE/"
    while pgrep -f "^$BASE/" > /dev/null; do sleep 0.1; done
    (cd "$BASE" && rm -rf Applications Library home log has-job refuses stubborn keeps-hooks \
        old-receipts)
    mkdir -p "$APPS" "$SUPPORT"
    : > "$BASE/log"
    id -un > "$BASE/console"
}
begin() { PATH="$BASE/bin:$PATH" "$BASE/bin/begin" "$1.app"; }
script() { # as the installer does, with a folder for temporary files that is not the user's
    (cd / && PATH="$BASE/bin:$PATH" TMPDIR="$BASE/roots" "$BASE/scripts/$1") > /dev/null 2>&1
}
running() {
    pgrep -fl "^$BASE/" | sed 's/.*\/highraven-*//; s/-tray.*//; s/ .*//; s/^$/ui/' | sort | lines
}
to_start() { lines < "$SUPPORT/to-start"; }
logged() { sort -u "$BASE/log" | lines; }

echo "== A new one"
clean
script main/preinstall
is "to start" "$(to_start)" "reporter ui"
put "$APPS"
script start-ui/postinstall
script start-reporter/postinstall
script finish/postinstall
is "runs" "$(running)" "reporter ui"
is "by" "$(logged)" "highraven autostart on highraven-reporter autostart on open High Raven.app"
works "the list is gone" test ! -e "$SUPPORT/to-start"

echo "== An upgrade"
for case in "all" "reporter" "nothing"; do
    clean
    put "$APPS"
    wanted="" commands=""
    if [ "$case" != nothing ]; then
        begin "$APPS/High Raven Reporter"
        wanted=reporter commands="highraven-reporter stop"
    fi
    if [ "$case" = all ]; then
        put_old "$APPS"
        begin "$APPS/High Raven"
        begin "$APPS/High Raven Collector"
        wanted="collector reporter ui"
        commands="highraven quit highraven-collector stop highraven-reporter stop"
    fi
    script main/preinstall
    is "$case ran: stopped" "$(running)" ""
    is "$case ran: asked to" "$(logged)" "$commands"
    works "$case ran: the collector's own app is gone" test ! -e "$APPS/High Raven Collector.app"
    : > "$BASE/log"
    script finish/postinstall
    is "$case ran: runs again" "$(running)" "$wanted"
    if [ "$case" = all ]; then
        has_run() { grep -qx "highraven-collector run" "$BASE/log"; }
        works "$case ran: and the headless collector in its place" has_run
    fi
done
clean
put "$APPS"
begin "$APPS/High Raven Reporter"
touch "$BASE/has-job"
script main/preinstall
script finish/postinstall
is "started at sign-in: by launchd" "$(running) $(grep -c open "$BASE/log")" "reporter 0"
clean
put "$APPS"
begin "$APPS/High Raven Reporter"
touch "$BASE/stubborn"
script main/preinstall
is "one that does not stop is ended" "$(running)" ""
clean
put "$APPS/High Raven"
touch "$APPS/High Raven/notes"
begin "$APPS/High Raven/High Raven Reporter"
script main/preinstall
is "from the folder of the first prerelease: stopped" "$(running)" ""
is "from it: what stays" "$(ls "$APPS/High Raven")" notes
is "from it: to start" "$(to_start)" "reporter ui"
clean
put "$APPS/High Raven"
put_old "$APPS/High Raven"
begin "$APPS/High Raven/High Raven Collector"
script main/preinstall
is "from it, where the collector ran: to start" "$(to_start)" "collector reporter ui"
clean
put "$APPS"
put_old "$APPS"
begin "$APPS/High Raven Collector"
script main/preinstall
is "from 0.4.0, where only the collector's app ran: to start" "$(to_start)" "collector reporter"
script finish/postinstall
is "and Reporter's app takes it over" "$(running)" "collector reporter"
clean
put "$APPS"
put_old "$APPS"
mkdir -p "$BASE/home/Library/LaunchAgents"
touch "$BASE/home/Library/LaunchAgents/$ID.collector.plist"
script main/preinstall
is "from 0.4.0, where the collector's app started at sign-in: to start" "$(to_start)" "reporter"
clean
put "$APPS"
put_old "$APPS"
touch "$BASE/old-receipts"
script main/preinstall
is "from 0.4.0 with the collector: its receipts are forgotten" "$(logged)" \
    "--forget com.rangelreale.highraven.collector --forget com.rangelreale.highraven.startcollector"
works "and its app is gone" test ! -e "$APPS/High Raven Collector.app"
clean
put "$APPS"
echo root > "$BASE/console"
script main/preinstall
works "nobody signed in: before" test $? = 0
script finish/postinstall
works "nobody signed in: after" test $? = 0
is "nobody signed in: nothing starts" "$(running)$(logged)" ""

echo "== The uninstaller"
uninstall() { # <answer>
    (cd / && printf '%s' "$1" | PATH="$BASE/bin:$PATH" "$BASE/scripts/uninstall") > /dev/null 2>&1
}
all_there() { [ "$(ls "$APPS" | wc -l)" -eq 2 ] && [ "$(running)" = "reporter ui" ]; }
for case in "no answer" "n" "no password" "hooks stay" "yes"; do
    clean
    put "$APPS"
    for app in "${NAMES[@]}"; do begin "$APPS/$app"; done
    [ "$case" != "no password" ] || touch "$BASE/refuses"
    [ "$case" != "hooks stay" ] || touch "$BASE/keeps-hooks"
    case $case in "no answer") uninstall "" ;; n) uninstall $'n\n' ;; *) uninstall $'y\n' ;; esac
    code=$?
    if [ "$case" = yes ]; then
        is "$case: exit code" $code 0
        is "$case: nothing runs or is left" "$(running)$(ls "$APPS")$(ls "$BASE/Library/Application Support")" ""
        is "$case: in this order" "$(lines < "$BASE/log")" \
            "highraven-reporter uninstall highraven-reporter autostart off highraven-reporter stop highraven-collector autostart off highraven-collector stop highraven autostart off highraven quit --forget $ID.main"
    else
        works "$case: all is there and runs" all_there
    fi
done

echo
[ "$FAILURES" = 0 ] || { echo "$FAILURES failed"; exit 1; }
echo "All of it is right."
