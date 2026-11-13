#!/usr/bin/env bash
# Copies the latest renders from art/out/rolling into docs/art/review/rolling, named so the order tells the story,
# recompressed to stay under 400 KB each, and builds the comparison sheets (first pass against second pass, the express
# against the target image). Run on the small machine after dev/final_renders.py, family.py and the express's --sheet run.
set -euo pipefail
cd "$(dirname "$0")/../../../.."
src=art/out/rolling; dst=docs/art/review/rolling
mkdir -p "$dst"
put() {  # put <source> <target> [max width]
  [[ -f "$1" ]] || { echo "missing $1"; return 0; }
  local q=88
  while :; do
    magick "$1" -resize "${3:-1920}x>" -quality $q "$dst/$2"
    [[ $(stat -c %s "$dst/$2") -lt 390000 || $q -le 50 ]] && break
    q=$((q - 6))
  done
  printf '%-40s %4d KB\n' "$2" $(( $(stat -c %s "$dst/$2") / 1024 ))
}
pair() {  # pair <left> <right> <target> [height]: two images side by side at the same height
  [[ -f "$1" && -f "$2" ]] || { echo "missing $1 or $2"; return 0; }
  local h="${4:-720}" tmp
  tmp=$(mktemp --suffix=.png)
  magick \( "$1" -resize "x$h" \) \( "$2" -resize "x$h" \) -background '#0d0d0d' -gravity center +smush 8 "$tmp"
  put "$tmp" "$3" 2400
  rm -f "$tmp"
}
for id in loco_express_a tender_a coach_a coach_brake_a loco_tank_a wagon_coal_a wagon_van_a wagon_brake_a; do
  put "$src/$id/${id}_far.jpg" "${id}_01_far.jpg"
  put "$src/$id/${id}_near.jpg" "${id}_02_near.jpg"
done
e=$src/loco_express_a
put "$e/loco_express_a_macro.jpg" loco_express_a_03_macro.jpg
put "$e/loco_express_a_sheet.jpg" loco_express_a_04_sheet.jpg 2200
put "$e/loco_express_a_motion_000.jpg" loco_express_a_05_motion_000.jpg
put "$e/loco_express_a_motion_090.jpg" loco_express_a_05_motion_090.jpg
put "$e/loco_express_a_hero.jpg" loco_express_a_06_hero.jpg
put "$e/loco_express_a_front.jpg" loco_express_a_07_front.jpg
put "$e/loco_express_a_cab.jpg" loco_express_a_08_cab.jpg
put "$src/family/family_far.jpg" family_01_far.jpg
put "$src/family/family_near.jpg" family_02_near.jpg
put "$src/family/family_mid.jpg" family_03_mid.jpg
put "$src/family/family_low.jpg" family_04_low.jpg
# the first pass (from git, saved by hand into art/out/rolling/first_pass_*.jpg) against the second
pair "$src/first_pass_macro.jpg" "$e/loco_express_a_macro.jpg" loco_express_a_00_first_and_second_pass_macro.jpg
pair "$src/first_pass_near.jpg" "$e/loco_express_a_near.jpg" loco_express_a_00_first_and_second_pass_near.jpg
# the target image against the express at the station, and its engine (cropped) against the macro shot
pair docs/art/keyart_real_station.jpg "$e/loco_express_a_hero.jpg" loco_express_a_09_target_and_hero.jpg
tmp=$(mktemp --suffix=.png)
magick docs/art/keyart_real_station.jpg -crop 620x349+560+420 +repage "$tmp"
pair "$tmp" "$e/loco_express_a_macro.jpg" loco_express_a_10_target_engine_and_macro.jpg
rm -f "$tmp"
put art/2d/rolling/loco_express_a_turnaround/loco_express_a_turnaround.png loco_express_a_00_concept.jpg 1536
put art/2d/rolling/coach_a_gamecam/coach_a_gamecam.png coach_a_00_concept.jpg 1400
put art/out/rolling/surfaces/paint_enamel_worn_tile2x2.jpg surface_paint_enamel_worn.jpg 1024
