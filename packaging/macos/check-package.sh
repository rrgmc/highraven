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
mkdir -p "$BASE/new" "$BASE/there/High Raven Collector.app"
while read -r where choice wanted; do
    is "$where: $choice" "$(offers "$BASE/$where" "$choice")" "$wanted"
done << 'END'
new main 1 true false
new startui 1 true true
new startcollector 1 true true
new finish 1 false true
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
[ "$1" = print ] || echo "$1" >> "$BASE/log"
# The file has-job is a loaded entry. One that was taken out is still there for a moment.
case $1 in
print)
    [ ! -f "$BASE/leaving" ] || { rm "$BASE/leaving"; exit 0; }
    [ -f "$BASE/has-job" ]
    ;;
bootout) mv "$BASE/has-job" "$BASE/leaving" ;;
bootstrap)
    [ ! -f "$BASE/leaving" ] && [ -f "$3" ] && [ ! -f "$BASE/no-entry" ] || exit 5
    touch "$BASE/has-job"
    [ -f "$BASE/not-let" ] || "$BASE/bin/begin" "$BASE/Applications/High Raven Collector.app"
    ;;
kickstart) # says that all is well also when macOS then ends the program
    [ -f "$BASE/has-job" ] || exit 1
    [ -f "$BASE/not-let" ] || "$BASE/bin/begin" "$BASE/Applications/High Raven Collector.app"
    ;;
esac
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
else
    echo "$*" >> "$BASE/log"
fi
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
# Begins a case: nothing runs, and nothing is there.
clean() {
    pkill -f "^$BASE/"
    while pgrep -f "^$BASE/" > /dev/null; do sleep 0.1; done
    (cd "$BASE" && rm -rf Applications Library home log has-job leaving no-entry not-let refuses stubborn keeps-hooks)
    mkdir -p "$APPS" "$SUPPORT"
    : > "$BASE/log"
    id -un > "$BASE/console"
}
begin() { PATH="$BASE/bin:$PATH" "$BASE/bin/begin" "$1.app"; }
script() { # as the installer does, with a folder for temporary files that is not the user's
    (cd / && HOME="$BASE/home" PATH="$BASE/bin:$PATH" TMPDIR="$BASE/roots" "$BASE/scripts/$1") \
        > /dev/null 2>&1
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
while read -r mark what wanted; do
    clean
    put "$APPS"
    begin "$APPS/High Raven Collector"
    mkdir -p "$BASE/home/Library/LaunchAgents"
    touch "$BASE/has-job" "$BASE/$mark" "$BASE/home/Library/LaunchAgents/$ID.collector.plist"
    script main/preinstall
    : > "$BASE/log"
    script finish/postinstall
    is "started at sign-in, ${what//_/ }: runs" "$(running)" collector
    is "started at sign-in, ${what//_/ }: by" "$(lines < "$BASE/log")" "$wanted"
done << 'END'
has-job let_run bootout bootstrap
not-let ended_by_macOS bootout bootstrap bootout open High Raven Collector.app
no-entry cannot_be_loaded bootout bootstrap open High Raven Collector.app
END
clean
put "$APPS"
begin "$APPS/High Raven Collector"
touch "$BASE/stubborn"
script main/preinstall
is "one that does not stop is ended" "$(running)" ""

clean
mkdir -p "$BASE/home"
ln -s "$BASE/home/kept" "$SUPPORT/to-start"
echo kept > "$BASE/home/kept"
script main/preinstall
is "a link in the place of the list: what it leads to stays" "$(cat "$BASE/home/kept")" kept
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
