#!/usr/bin/env bash
# Engine against Blender: puts the stills of a -wxscene run next to the Blender proof images
# (docs/art/review/weather) and writes the pairs to docs/review/ue-weather/ (JPG, under 500 KB each).
#
# tools/buildpc/ue-cycle.sh wx-proof shots 0 --editor --pull all -wxscene
#   tools/weather/pairs.sh [game/Saved/cycles/wx-proof]
#
# Per subject: far (clean | age 0.5), near (clean | age 0.5), near ages (0.2 | 0.5 | 0.9); the engine
# on top, Blender below. Then the station scene stills on their own, clean against weathered.
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
src="${1:-$repo/game/Saved/cycles/wx-proof}"
blender="$repo/docs/art/review/weather"
out="$repo/docs/review/ue-weather"
mkdir -p "$out"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
W=2000

still() { ls "$src"/*_"$1".jpg 2>/dev/null | head -1; }
label() { magick "$1" -gravity NorthWest -fill white -undercolor '#000000B0' -font Adwaita-Sans-Bold -pointsize "${3:-26}" -annotate +0+0 " $2 " "$1"; }
row() {   # row <out> <label> <still name>...
  local o="$1" text="$2"; shift 2
  local files=()
  for n in "$@"; do
    local f; f="$(still "$n")"
    [[ -n "$f" ]] || { echo "missing still: $n" >&2; return 1; }
    files+=("$f")
  done
  local each=$(( W / ${#files[@]} ))
  magick "${files[@]}" -resize "${each}x" +append "$o"
  label "$o" "$text"
}
pair() {  # pair <out name> <blender image> <engine label> <still name>...
  local name="$1" b="$2" text="$3"; shift 3
  [[ -f "$blender/$b" ]] || { echo "missing Blender image: $b" >&2; return 0; }
  row "$tmp/e.jpg" "UNREAL  $text" "$@" || return 0
  magick "$blender/$b" -resize "${W}x" "$tmp/b.jpg"
  label "$tmp/b.jpg" "BLENDER  $text"
  magick "$tmp/e.jpg" "$tmp/b.jpg" -append -strip -sampling-factor 4:2:0 -define jpeg:extent=480kb "$out/$name.jpg"
  echo "$out/$name.jpg  $(( $(stat -c %s "$out/$name.jpg") / 1024 )) KB"
}

for s in 01_loco 02_coach 03_track 04_cottage 05_terrace 06_station 07_viaduct; do
  pair "${s}_1_far"  "${s}_1_far_before_after.jpg"       "far: clean | age 0.5"       "${s}_far_a_before" "${s}_far_c_age50"
  pair "${s}_2_near" "${s}_2_near_before_after.jpg"      "near: clean | age 0.5"      "${s}_near_a_before" "${s}_near_c_age50"
  pair "${s}_3_ages" "${s}_3_near_ages_02_05_09.jpg"     "near: age 0.2 | 0.5 | 0.9"  "${s}_near_b_age20" "${s}_near_c_age50" "${s}_near_d_age90"
done
pair "01_loco_4_macro" "01_loco_4_macro_before_after.jpg" "12 m: clean | age 0.5" "01_loco_macro_a_before" "01_loco_macro_c_age50"

single() {  # single <out name> <label> <still name>...
  local name="$1" text="$2"; shift 2
  row "$tmp/s.jpg" "UNREAL  $text" "$@" || return 0
  magick "$tmp/s.jpg" -strip -sampling-factor 4:2:0 -define jpeg:extent=480kb "$out/$name.jpg"
  echo "$out/$name.jpg  $(( $(stat -c %s "$out/$name.jpg") / 1024 )) KB"
}
single 10_station_game   "the station at gameplay distance: clean | weathered" 11_station_game_clean 10_station_game
single 12_station_mid    "the station, 120 m: clean | weathered"               13_station_mid_clean 12_station_mid
single 14_station_keyart "as the target image frames it: clean | weathered"    15_station_keyart_clean 14_station_keyart
single 16_station_sunlit "the express in the sun" 16_station_sunlit
single 17_goods_near     "the goods train, the worst kept thing on the map" 17_goods_near
single 18_street         "the street: every house its own age" 18_street
single 19_loco_12m       "the express from 12 m" 19_loco_12m
