#!/bin/sh
# Takes High Raven off this Mac. A double-click opens it in Terminal. Everything but the last step
# runs as the user, whose settings and sign-in entries they are.

REPORTER="/Applications/High Raven Reporter.app/Contents/MacOS/highraven-reporter"
COLLECTOR="/Applications/High Raven Reporter.app/Contents/MacOS/highraven-collector"
UI="/Applications/High Raven.app/Contents/MacOS/highraven"

if [ "$(id -u)" = 0 ]; then
    echo "Run this without sudo. It asks for the password when it needs it."
    exit 1
fi

echo "This removes High Raven and High Raven Reporter with its collector, and takes the hooks"
echo "out of the settings of Claude Code, Codex and Antigravity."
echo "What High Raven has stored stays in ~/.highraven."
printf "Remove them? [y/N] "
read -r answer || exit 1
case $answer in
y | Y | yes) ;;
*)
    echo "Nothing was removed."
    exit 0
    ;;
esac

# Before anything is changed.
if ! sudo -v; then
    echo "Nothing was removed."
    exit 1
fi

# Without its program, every session would show an error for each hook.
if [ -x "$REPORTER" ]; then
    if ! "$REPORTER" uninstall; then
        echo "The hooks could not be taken out, so nothing else was removed."
        exit 1
    fi
    "$REPORTER" autostart off
    "$REPORTER" stop
fi
if [ -x "$COLLECTOR" ]; then
    "$COLLECTOR" autostart off # of the collector's own app of 0.4.0, when Reporter's has not yet
    "$COLLECTOR" stop
fi
if [ -x "$UI" ]; then
    "$UI" autostart off
    "$UI" quit
fi
# Each finishes what it is doing first.
for _ in 1 2 3 4 5 6 7 8 9 10; do
    pgrep -f '^/Applications/High Raven.*\.app/Contents/MacOS/highraven' > /dev/null || break
    sleep 1
done

sudo rm -rf "/Applications/High Raven.app" "/Applications/High Raven Reporter.app" \
    "/Applications/High Raven Collector.app" "/Library/Application Support/High Raven"
for package in $(pkgutil --pkgs | grep '^com\.rangelreale\.highraven\.'); do
    sudo pkgutil --forget "$package" > /dev/null
done
echo "High Raven is removed. For a clean end, delete the folder ~/.highraven too."
