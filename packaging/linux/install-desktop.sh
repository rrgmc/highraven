#!/bin/sh
# Puts High Raven's programs and icons into the menu of the desktop, for this user alone, or takes
# them out again. It changes nothing else: High Raven runs without it too, but Wayland shows a
# window's icon only for a program that it knows from here. Run it again after moving the folder.
#
#   sh install-desktop.sh
#   sh install-desktop.sh --remove
set -eu

case "${1:-}" in
'') remove= ;;
--remove) remove=1 ;;
*)
    echo "usage: install-desktop.sh [--remove]" >&2
    exit 2
    ;;
esac

here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-}
case "$data" in
/*) ;;
*) data=${HOME:?}/.local/share ;; # the specification ignores a relative one
esac

# The folder as it stands in quotes after Exec=: what has a meaning there is escaped, once for the
# string of the file and once for the quotes, and "%" is doubled.
quoted=$(printf '%s' "$here" | sed -e 's/\\/\\\\\\\\/g' -e 's/["`$]/\\\\&/g' -e 's/%/%%/g')
# And as the replacement of sed.
quoted=$(printf '%s' "$quoted" | sed -e 's/[\\&|]/\\&/g')

for file in "$here"/share/applications/*.desktop; do
    name=$(basename "$file")
    if [ -n "$remove" ]; then
        rm -f "${data:?}/applications/${name:?}"
        continue
    fi
    mkdir -p "$data/applications"
    sed "s|^Exec=\(.*\)\$|Exec=\"$quoted/\1\"|" "$file" > "$data/applications/$name"
done
# The collector's own app of 0.4.0, which is gone.
rm -f "${data:?}/applications/highraven-collector-tray.desktop" \
    "$data"/icons/hicolor/*/apps/highraven-collector-tray.png
for file in "$here"/share/icons/hicolor/*/apps/*.png; do
    icon=${file#"$here/share/icons/hicolor/"}
    if [ -n "$remove" ]; then
        rm -f "${data:?}/icons/hicolor/${icon:?}"
        continue
    fi
    mkdir -p "$data/icons/hicolor/$(dirname "$icon")"
    cp "$file" "$data/icons/hicolor/$icon"
done

# Both only make the desktop notice sooner.
if [ -d "$data/applications" ] && command -v update-desktop-database > /dev/null; then
    update-desktop-database -q "$data/applications" || true
fi
[ ! -d "$data/icons/hicolor" ] || touch "$data/icons/hicolor"
