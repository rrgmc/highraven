#!/bin/sh
# Puts the website together in build/site, or in the folder given: site/ and the pictures of the
# README. .github/workflows/pages.yml publishes that folder.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$root/build/site}
mkdir -p "$out/images"
cp "$root"/site/* "$out/"
cp "$root/docs/images/dashboard.png" "$root/docs/images/dashboard-dark.png" \
    "$root/docs/images/dashboard-full.png" "$root/docs/images/details.png" \
    "$root/docs/images/layout-calm.png" "$root/docs/images/layout-settings.png" "$out/images/"
echo "$out"
