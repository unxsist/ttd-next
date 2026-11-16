#!/usr/bin/env bash
# The interface directions as full-screen pictures (docs/ui/revisit.md): headless Chromium at 3440 x 1440.
# tools/guide/shots.sh [out_dir] (default the working notes)
set -eu
cd "$(dirname "$0")/../.."
out=${1:-build/frames}; tmp=$(mktemp -d "${TMPDIR:-/tmp}/shots-XXXX")
shot() { chromium --headless --hide-scrollbars --force-device-scale-factor=1 --window-size=3440,1440 --virtual-time-budget=4000 \
  --allow-file-access-from-files --screenshot="$tmp/$1.png" "file://$PWD/ui/prototype/revisit/$2" >/dev/null 2>&1
  magick "$tmp/$1.png" -quality 70 "$out/$1.jpg"; echo "$out/$1.jpg"; }
for d in a b c; do for m in calm build train newgame; do shot "ui_direction_${d}_${m}" "$d.html?m=$m"; done; done
shot ui_direction_c_menu "c.html?m=calm&menu=1"
shot ui_direction_a_vehicles "a.html?m=vehicles"
rm -rf "$tmp"
