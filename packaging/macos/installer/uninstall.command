#!/bin/sh
# Takes High Raven off this Mac. A double-click opens it in Terminal. Everything but the last step
# runs as the user, whose settings and sign-in entries they are.
#
# The password comes last, once none of the programs in /Applications runs any more: every
# administrator's program may replace those, and what they start here could use it.

PATH=/usr/bin:/bin:/usr/sbin:/sbin

COLLECTOR="/Applications/High Raven Collector.app/Contents/MacOS/highraven-collector"
UI="/Applications/High Raven.app/Contents/MacOS/highraven"

if [ "$(id -u)" = 0 ]; then
    echo "Run this without sudo. It asks for the password when it needs it."
    exit 1
fi

echo "This removes High Raven and its collector, and takes the hooks out of"
echo "the settings of Claude Code, Codex and Antigravity."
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

# Forgets a password that was given in this window before.
sudo -k

# Without its program, every session would show an error for each hook.
if [ -x "$COLLECTOR" ]; then
    if ! "$COLLECTOR" uninstall; then
        echo "The hooks could not be taken out, so nothing else was removed."
        exit 1
    fi
    "$COLLECTOR" autostart off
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

echo "The password of this Mac is needed to delete the apps."
# shellcheck disable=SC2016 # $package is for the inner shell
if ! sudo sh -c '
    rm -rf "/Applications/High Raven.app" "/Applications/High Raven Collector.app" \
        "/Library/Application Support/High Raven" || exit 1
    for package in $(pkgutil --pkgs | grep "^com\.rangelreale\.highraven\."); do
        pkgutil --forget "$package" > /dev/null
    done'; then
    echo
    echo "The apps are still in /Applications. The hooks are out of the settings, and nothing of"
    echo "High Raven runs or starts at sign-in. To delete the apps, run this again, or move them"
    echo "to the Trash. To keep them, open High Raven Collector and install the hooks again."
    exit 1
fi
sudo -k
echo "High Raven is removed. For a clean end, delete the folder ~/.highraven too."
