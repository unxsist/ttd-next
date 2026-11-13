#!/usr/bin/env bash
# Copies the weathering review images from art/out/weather/ into docs/art/review/weather/, each under 400 KB.
#   art/blender/weather/review_images.sh
# Run the proof and the scene first (docs/art/weathering.md, "How to use it in a review render").
set -eu
cd "$(dirname "$0")/../../.."
src=art/out/weather
dst=docs/art/review/weather
mkdir -p "$dst"
put() {  # put <source> <name> [max width]
  [ -f "$1" ] || { echo "missing $1"; return 0; }
  magick "$1" -resize "${3:-2200}x>" -define jpeg:extent=390kb "$dst/$2"
}
n=1
for s in loco coach track cottage terrace station viaduct; do
  i=$(printf '%02d' $n)
  put $src/proof/${s}_far_pair.jpg  ${i}_${s}_1_far_before_after.jpg
  put $src/proof/${s}_near_pair.jpg ${i}_${s}_2_near_before_after.jpg
  put $src/proof/${s}_near_ages.jpg ${i}_${s}_3_near_ages_02_05_09.jpg
  [ $s = loco ] && put $src/proof/${s}_macro_pair.jpg ${i}_${s}_4_macro_before_after.jpg
  n=$((n + 1))
done
put $src/scene/scene_far_pair.jpg   10_scene_1_far_before_after.jpg
put $src/scene/scene_far_after.jpg  10_scene_2_far_after.jpg 1920
put $src/scene/scene_near_pair.jpg  10_scene_3_near_before_after.jpg
put $src/scene/scene_near_after.jpg 10_scene_4_near_after.jpg 1920
put $src/scene/scene_yard_pair.jpg  10_scene_5_yard_before_after.jpg
put $src/scene/scene_yard_after.jpg 10_scene_6_yard_after.jpg 1920
for m in loco_express_a station_building_a house_cottage_a; do
  put $src/masks/${m}_wmask_3d.jpg 20_mask_${m}.jpg 1920
done
if ls $src/overlays/*_tile.jpg >/dev/null 2>&1; then
  magick montage $src/overlays/*_tile.jpg -tile 5x -geometry 384x256+4+4 -background '#1c1c1c' -quality 86 /tmp/wx_overlays.jpg
  put /tmp/wx_overlays.jpg 30_overlays_tiled.jpg 2000
  rm -f /tmp/wx_overlays.jpg
fi
ls -la "$dst" | awk '{print $5, $9}'
