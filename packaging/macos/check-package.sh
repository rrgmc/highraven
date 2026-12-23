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
    "./finish.pkg ./main.pkg ./start-collector.pkg ./start-ui.pkg"
for app in main.pkg/"High Raven" main.pkg/"High Raven Collector"; do
    bundle="${app%%/*}/Payload/Applications/${app#*/}.app"
    works "${app#*/}: signature" codesign --verify --deep --strict "$bundle"
    for program in "$bundle"/Contents/MacOS/*; do
        is "$(basename "$program"): architectures" "$(lipo -archs "$program" | xargs)" "x86_64 arm64"
    done
done
works "the collector's app has the headless one" \
    test -x "main.pkg/Payload/Applications/High Raven Collector.app/Contents/MacOS/highraven-collector"
is "main: stays in Applications" "$(sed -n '/<relocate>/,/<\/relocate>/p' main.pkg/PackageInfo)" ""
is "main: owner" "$(lsbom -p UG "$BASE/parts/main.pkg/Bom" | sort -u | tr '\t' ':')" "root:wheel"
# Root owns it, so the user needs the permissions of the others: to read, and to run what root can.
is "main: for every user" "$(lsbom -p mf "$BASE/parts/main.pkg/Bom" |
    awk '$1 !~ /^12/ && $1 !~ /(755|644)$/' | head -n 3)" ""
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
mkdir -p "$BASE/new" "$BASE/old/High Raven Reporter.app" "$BASE/there/High Raven Collector.app"
while read -r where choice wanted; do
    is "$where: $choice" "$(offers "$BASE/$where" "$choice")" "$wanted"
done << 'END'
new main 1 true false
new startui 1 true true
new startcollector 1 true true
new finish 1 false true
old startui 0 false true
old startcollector 0 false true
there startui 0 false true
there startcollector 0 false true
there finish 1 false true
END

# The scripts and the uninstaller, with folders of ours, and commands of ours before the system's.
mkdir -p "$BASE/bin" "$BASE/scripts"
for file in */Scripts/* "main.pkg/Payload/Library/Application Support/High Raven"/*.command; do
    case $file in *.command) to=uninstall ;; *) to=${file/.pkg\/Scripts/} ;; esac
    mkdir -p "$(dirname "$BASE/scripts/$to")"
    sed -e "s#/Applications#$APPS#g" -e "s#/Library/Application Support#$BASE&#g" \
        -e "s#^PATH=/usr/bin#PATH=$BASE/bin:/usr/bin#" "$file" > "$BASE/scripts/$to"
done
cat > "$BASE/bin/stat" << 'END'
cat "$BASE/console"
END
cat > "$BASE/bin/launchctl" << 'END'
[ "$1" != asuser ] || { shift 2; exec "$@"; }
echo "$*" >> "$BASE/log"
[ -f "$BASE/has-job" ] && "$BASE/bin/begin" "$BASE/Applications/High Raven Collector.app"
END
cat > "$BASE/bin/sudo" << 'END'
case $1 in
-k) ;;
-u) shift 3; "$@" ;;
*) echo password >> "$BASE/log"; [ ! -f "$BASE/refuses" ] && "$@" ;;
esac
END
cat > "$BASE/bin/open" << 'END'
echo "open $(basename "$1")" >> "$BASE/log"
# One that runs only shows its window. The headless collector in the app is not the app.
for program in "$1"/Contents/MacOS/*; do main=$program; done
pgrep -f "^$main( |\$)" > /dev/null || "$BASE/bin/begin" "$1"
END
cat > "$BASE/bin/pkgutil" << 'END'
if [ "$1" = --pkgs ]; then
    printf '%s\n' com.example.other com.rangelreale.highraven.main
    [ ! -f "$BASE/old-receipts" ] ||
        printf '%s\n' com.rangelreale.highraven.collector com.rangelreale.highraven.startreporter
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
"run storing") exec -a "$0" sleep 600 ;; # the headless collector
uninstall) [ ! -f "$BASE/keeps-hooks" ] ;;
esac
exit
END
for file in "$BASE/bin"/*; do
    sed -i '' '1s/^/#!\/bin\/bash\'$'\n''/' "$file"
done
chmod -R 755 "$BASE/bin" "$BASE/scripts" "$BASE/program"

NAMES=("High Raven" "High Raven Collector")
put_app() { # <folder> <app> <program>...
    local to="$1/$2.app/Contents/MacOS"
    shift 2
    mkdir -p "$to"
    for program in "$@"; do cp "$BASE/program" "$to/$program"; done
}
put() { # <folder>: the two apps
    put_app "$1" "High Raven" highraven
    put_app "$1" "High Raven Collector" highraven-collector highraven-collector-tray
}
put_old() { # <folder>: those of before 0.6.0
    put_app "$1" "High Raven" highraven
    put_app "$1" "High Raven Reporter" highraven-collector highraven-reporter highraven-reporter-tray
}
put_two() { # <folder>: those of 0.4.0, where the collector had an app of its own
    put_old "$1"
    put_app "$1" "High Raven Collector" highraven-collector highraven-collector-tray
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
is "to start" "$(to_start)" "collector ui"
put "$APPS"
script start-ui/postinstall
script start-collector/postinstall
script finish/postinstall
is "runs" "$(running)" "collector ui"
is "by" "$(logged)" "highraven autostart on highraven-collector autostart on open High Raven.app"
works "the list is gone" test ! -e "$SUPPORT/to-start"

echo "== An upgrade"
for case in "all" "collector" "nothing"; do
    clean
    put "$APPS"
    wanted="" commands=""
    if [ "$case" != nothing ]; then
        begin "$APPS/High Raven Collector"
        wanted=collector commands="highraven-collector stop"
    fi
    if [ "$case" = all ]; then
        begin "$APPS/High Raven"
        wanted="collector ui"
        commands="highraven quit highraven-collector stop"
    fi
    script main/preinstall
    is "$case ran: stopped" "$(running)" ""
    is "$case ran: asked to" "$(logged)" "$commands"
    works "$case ran: the app stays" test -e "$APPS/High Raven Collector.app"
    : > "$BASE/log"
    script finish/postinstall
    is "$case ran: runs again" "$(running)" "$wanted"
done
clean
put "$APPS"
begin "$APPS/High Raven Collector"
touch "$BASE/has-job"
script main/preinstall
script finish/postinstall
is "started at sign-in: by launchd" "$(running) $(grep -c open "$BASE/log")" "collector 0"
clean
put "$APPS"
begin "$APPS/High Raven Collector"
touch "$BASE/stubborn"
script main/preinstall
is "one that does not stop is ended" "$(running)" ""

echo "== From before 0.6.0, with Reporter's app"
for case in "all" "nothing"; do
    clean
    put_old "$APPS"
    wanted=""
    if [ "$case" = all ]; then
        begin "$APPS/High Raven"
        begin "$APPS/High Raven Reporter"
        wanted="collector ui"
    fi
    script main/preinstall
    is "$case ran: stopped" "$(running)" ""
    works "$case ran: the old app is gone" test ! -e "$APPS/High Raven Reporter.app"
    put "$APPS" # as the installer does then
    : > "$BASE/log"
    script finish/postinstall
    is "$case ran: runs again" "$(running)" "$wanted"
    has_renewed() { grep -qx "highraven-collector renew" "$BASE/log"; }
    works "$case ran: the hooks are renewed" has_renewed
done
clean
put_old "$APPS/High Raven"
touch "$APPS/High Raven/notes"
begin "$APPS/High Raven/High Raven Reporter"
script main/preinstall
is "from the folder of the first prerelease: stopped" "$(running)" ""
is "from it: what stays" "$(ls "$APPS/High Raven")" notes
is "from it: to start" "$(to_start)" "collector old ui"
clean
put_old "$BASE/home/other"
ln -s "$BASE/home/other" "$APPS/High Raven"
ln -s "$BASE/home/kept" "$SUPPORT/to-start"
echo kept > "$BASE/home/kept"
script main/preinstall
is "a link in the place of that folder: what it leads to stays" \
    "$(ls "$BASE/home/other" | lines)" "High Raven Reporter.app High Raven.app"
is "a link in the place of the list: what it leads to stays" "$(cat "$BASE/home/kept")" kept
clean
put_two "$APPS/High Raven"
begin "$APPS/High Raven/High Raven Collector"
script main/preinstall
is "from it, where the collector ran: to start" "$(to_start)" "storing collector old ui"
clean
put_two "$APPS"
begin "$APPS/High Raven Collector"
script main/preinstall
is "from 0.4.0, where only the collector's app ran: to start" "$(to_start)" "storing collector old"
works "and that app is gone" test ! -e "$APPS/High Raven Collector.app"
put "$APPS"
script finish/postinstall
has_stored() { grep -qx "highraven-collector run storing" "$BASE/log"; }
works "the headless collector takes its place" has_stored
has_app() { pgrep -f "highraven-collector-tray" > /dev/null; }
works "and the app runs" has_app
clean
put_two "$APPS"
mkdir -p "$BASE/home/Library/LaunchAgents"
touch "$BASE/home/Library/LaunchAgents/$ID.collector.plist"
script main/preinstall
is "from 0.4.0, where the collector's app started at sign-in: to start" "$(to_start)" "collector old"
clean
put_old "$APPS"
touch "$BASE/old-receipts"
script main/preinstall
is "the receipts of what is gone are forgotten" "$(logged)" \
    "--forget com.rangelreale.highraven.collector --forget com.rangelreale.highraven.startreporter"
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
all_there() { [ "$(ls "$APPS" | wc -l)" -eq 2 ] && [ "$(running)" = "collector ui" ]; }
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
            "highraven-collector uninstall highraven-collector autostart off highraven-collector stop highraven autostart off highraven quit password --forget $ID.main"
    elif [ "$case" = "no password" ]; then
        works "$case: it fails" test $code != 0
        is "$case: nothing runs" "$(running)" ""
        is "$case: the apps are there" "$(ls "$APPS" | wc -l | tr -d ' ')" 2
    else
        works "$case: all is there and runs" all_there
    fi
done

echo
[ "$FAILURES" = 0 ] || { echo "$FAILURES failed"; exit 1; }
echo "All of it is right."
