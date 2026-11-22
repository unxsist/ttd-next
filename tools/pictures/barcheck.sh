#!/usr/bin/env bash
# Our bar beside the mock-up's at the same size (art-icons): the mock-up's bar and works tray cropped 1:1 from
# art/2d/ui2/look_light/ui2_light.png (2580 x 1080), and the same buttons drawn from the atlas (what ships) on an ivory
# card at the same size, scaled as the game scales them. Shown at 1:1 and at 2x (nearest) for a close look.
#   tools/pictures/barcheck.sh [out.jpg]     (default docs/steps/frames/n2_pictures_bar_check.jpg)
set -euo pipefail
cd "$(dirname "$0")/../.."
out="${1:-docs/steps/frames/n2_pictures_bar_check.jpg}"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
python3 tools/pictures/unpack.py "$tmp/a" >/dev/null
card='#f4efe4'; btn='#ebe5d8'
b() {  # name px button dim
  local f="$tmp/a/$1.png" o="$tmp/b_$1_$2${4:+_d}.png"
  magick "$f" -filter box -resize "$2x$2!" -unsharp 0x0.8+0.35+0 "$tmp/p.png"
  if [[ -n "${4:-}" ]]; then
    magick "$tmp/p.png" \( +clone -alpha off -colorspace gray -evaluate multiply 0.45 -evaluate add 50% \) +swap -compose copy-opacity -composite -alpha set -channel A -evaluate multiply 0.8 +channel "$tmp/p.png"
  fi
  magick -size "$3x$3" xc:none -fill "$btn" -draw "roundrectangle 0,0,$(($3-1)),$(($3-1)),5,5" "$tmp/p.png" -gravity center -composite "$o"
  echo "$o"
}
bar=(); for n in pic_track pic_station pic_depot pic_signal pic_bridge pic_tunnel pic_sawmill pic_trains pic_land; do bar+=("$(b $n 54 58)"); done
magick -background none "${bar[@]}" +smush 6 +repage "$tmp/bar.png"
tray=(); tray+=("$(b pic_sawmill 108 116)" "$(b pic_camp 108 116)" "$(b pic_brickworks 108 116 d)" "$(b pic_ironworks 108 116 d)")
magick -background none "${tray[@]}" +smush 8 +repage "$tmp/tray.png"
magick -size 1000x230 xc:"$card" "$tmp/tray.png" -geometry +190+8 -composite "$tmp/bar.png" -geometry +12+160 -composite "$tmp/ours.png"
magick art/2d/ui2/look_light/ui2_light.png -resize 2580x1080! -crop 1000x230+890+840 +repage "$tmp/mock.png"
magick -background '#333' -fill white -font game/Content/Ui/Fonts/Inter-Medium.ttf -pointsize 14 \
  \( "$tmp/mock.png" -gravity northwest -splice 0x20 -annotate +6+2 'mock-up (1:1)' \) \
  \( "$tmp/ours.png" -gravity northwest -splice 0x20 -annotate +6+2 'ours, from pictures.bin (1:1)' \) -append "$tmp/one.png"
magick "$tmp/one.png" \( "$tmp/one.png" -crop 500x500+0+0 +repage -filter point -resize 200% \) -background '#333' +append -quality 92 "$out"
echo "$out"
