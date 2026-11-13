#!/usr/bin/env bash
# Hollowbrook clean against weathered: pairs the stills of the weather shot list and writes them to
# docs/review/ue-weather/ (JPG, under 500 KB each).
#
# tools/buildpc/ue-cycle.sh wx-hollowbrook shots 0 --editor --shots game/Content/Data/shots/weather.txt --pull all
#   tools/weather/hollowbrook.sh [game/Saved/cycles/wx-hollowbrook]
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
src="${1:-$repo/game/Saved/cycles/wx-hollowbrook}"
out="$repo/docs/review/ue-weather"
mkdir -p "$out"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
n=20
for view in classic village close station station_near express goods track rails150; do
  a="$(ls "$src"/*_"${view}"_a_clean.jpg 2>/dev/null | head -1)"; b="$(ls "$src"/*_"${view}"_b_weathered.jpg 2>/dev/null | head -1)"
  [[ -n "$a" && -n "$b" ]] || { echo "missing stills for $view" >&2; continue; }
  magick "$a" -resize 1000x -gravity NorthWest -fill white -undercolor '#000000B0' -font Adwaita-Sans-Bold -pointsize 22 -annotate +0+0 " CLEAN (wx.off 1) " "$tmp/a.jpg"
  magick "$b" -resize 1000x -gravity NorthWest -fill white -undercolor '#000000B0' -font Adwaita-Sans-Bold -pointsize 22 -annotate +0+0 " WEATHERED  Hollowbrook, $view " "$tmp/b.jpg"
  o="$out/${n}_hollowbrook_${view}.jpg"
  magick "$tmp/a.jpg" "$tmp/b.jpg" +append -strip -sampling-factor 4:2:0 -define jpeg:extent=480kb "$o"
  echo "$o  $(( $(stat -c %s "$o") / 1024 )) KB"
  n=$((n + 1))
done
