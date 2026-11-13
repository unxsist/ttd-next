#!/usr/bin/env bash
# Copies the latest renders from art/out/rolling into docs/art/review/rolling, named so the order tells the story,
# recompressed to stay under 400 KB each. Run on the small machine after tools/buildpc/bl.sh... build_all.py.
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
  printf '%-34s %4d KB\n' "$2" $(( $(stat -c %s "$dst/$2") / 1024 ))
}
for id in loco_express_a tender_a coach_a coach_brake_a loco_tank_a wagon_coal_a wagon_van_a wagon_brake_a; do
  put "$src/$id/${id}_far.jpg" "${id}_01_far.jpg"
  put "$src/$id/${id}_near.jpg" "${id}_02_near.jpg"
done
put "$src/loco_express_a/loco_express_a_macro.jpg" loco_express_a_03_macro.jpg
put "$src/loco_express_a/loco_express_a_sheet.jpg" loco_express_a_04_sheet.jpg 2200
put "$src/family/family_far.jpg" family_01_far.jpg
put "$src/family/family_mid.jpg" family_03_mid.jpg
put "$src/family/family_near.jpg" family_02_near.jpg
put art/2d/rolling/loco_express_a_turnaround/loco_express_a_turnaround.png loco_express_a_00_concept.jpg 1536
put art/2d/rolling/coach_a_gamecam/coach_a_gamecam.png coach_a_00_concept.jpg 1400
