#!/usr/bin/env bash
# Review sheets of the first age's pictures at real size (art-age, the notes of step 2b-assets section 10), from what
# ships (game/Content/Ui/pictures.bin through unpack.py), scaled as the game scales them:
#   tools/pictures/sheet_age.sh
# 1. docs/steps/frames/n3_art_pictures.jpg: a bar of the age's buttons at 58 px and its trays at 116 px, the new
#    pictures with their names, the goods at the stock strip's 32 px, trains from the side pictures with the goods engine.
# 2. docs/steps/frames/n3_art_loops.jpg: every frame loop as a strip of its eight frames at 116 px.
# The cards and buttons are plain rectangles standing in for the interface's styling; only the pictures are the point.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
src="$tmp/atlas"; python3 tools/pictures/unpack.py "$src" >/dev/null
font="game/Content/Ui/Fonts/Inter-Medium.ttf"
card='#f4efe4'; btn='#e9e2d3'; ink='#3a2f26'

pic() {  # <name> <height px> [dim] -> the picture scaled as the game does (an area filter, a light unsharp mask)
  local n="$1" h="$2" dim="${3:-}" out="$tmp/$1_$2${3:+_d}.png" f="$src/$1.png" w
  [[ -f "$out" ]] && { echo "$out"; return; }
  if [[ ! -f "$f" ]]; then magick -size "${h}x${h}" xc:'#c9b9a0' -alpha set -channel A -evaluate set 70% +channel "$out"; echo "$out"; return; fi
  if [[ "$n" == side_* ]]; then w=$(( h * 256 / 144 )); else w=$h; fi
  magick "$f" -filter box -resize "${w}x${h}!" -unsharp 0x0.8+0.35+0 "$out"
  if [[ -n "$dim" ]]; then
    magick "$out" \( +clone -alpha off -colorspace gray -evaluate multiply 0.45 -evaluate add 50% \) +swap -compose copy-opacity -composite \
      -alpha set -channel A -evaluate multiply 0.8 +channel "$out"
  fi
  echo "$out"
}
button() {  # <name> <pic px> <button px> [dim]
  local out="$tmp/btn_$1_$2_${3}${4:+_d}.png"
  magick -size "${3}x${3}" xc:none -fill "$btn" -draw "roundrectangle 0,0,$(($3-1)),$(($3-1)),6,6" "$(pic "$1" "$2" "${4:-}")" -gravity center -composite "$out"
  echo "$out"
}
labelled() {  # <name> <pic px> <button px>
  local out="$tmp/lab_$1_$2.png"
  magick "$(button "$1" "$2" "$3")" -background none -fill "$ink" -font "$font" -pointsize 10 -gravity center label:"$1" -append "$out"
  echo "$out"
}
row() { local out="$1" gap="$2"; shift 2; magick -background none "$@" -gravity south +smush "$gap" +repage "$out"; }
title() { magick -background none -fill "$ink" -font "$font" -pointsize 13 label:"$1" "$tmp/t_$2.png"; echo "$tmp/t_$2.png"; }

# the bar as the age has it, and the works tray and the trains tray above it
bar=(); for n in pic_track pic_station pic_depot pic_signal pic_bridge pic_tunnel pic_works pic_trains pic_land; do bar+=("$(button $n 54 58)"); done
row "$tmp/bar.png" 6 "${bar[@]}"
tray=(); for n in pic_sawmill pic_ironworks; do tray+=("$(button $n 108 116)"); done; tray+=("$(button pic_brickworks 108 116 d)")
row "$tmp/tray.png" 8 "${tray[@]}"
eng=(); for n in pic_veh_tank_engine pic_veh_tender_engine pic_veh_goods_engine pic_veh_coach pic_veh_open_wagon_coal pic_veh_open_wagon_ore pic_veh_log_wagon_iron; do eng+=("$(button $n 108 116)"); done
row "$tmp/eng.png" 8 "${eng[@]}"
src_row=(); for n in pic_camp pic_pit pic_mine; do src_row+=("$(button $n 108 116)"); done; src_row+=("$(button pic_pit 108 116 d)" "$(button pic_mine 108 116 d)")
row "$tmp/sources.png" 8 "${src_row[@]}"
# the new pictures by name at the bar's size
new=(pic_pit pic_mine pic_ironworks pic_crane pic_site pic_hamlet pic_village pic_town pic_city pic_station_big node_supplies node_iron_bridges
     pic_veh_goods_engine pic_veh_open_wagon_coal pic_veh_open_wagon_ore pic_veh_log_wagon_iron good_coal good_ore good_iron good_passengers)
labs=(); for n in "${new[@]}"; do labs+=("$(labelled $n 58 66)"); done
row "$tmp/new1.png" 10 "${labs[@]:0:10}"; row "$tmp/new2.png" 10 "${labs[@]:10}"
big=(); for n in pic_pit pic_mine pic_ironworks pic_site pic_city pic_station_big good_passengers pic_crane; do big+=("$(button $n 108 116)"); done
row "$tmp/big.png" 8 "${big[@]}"
# the stock strip's goods at 32 px, and trains from side pictures at the panel's 40 px and at 80 px
goods=(); for n in good_timber good_coal good_iron good_ore good_logs good_passengers; do goods+=("$(pic $n 32)"); done
row "$tmp/goods.png" 14 "${goods[@]}"
train() { local out="$1" h="$2"; shift 2; local parts=(); for n in "$@"; do parts+=("$(pic side_veh_$n "$h")"); done; row "$out" 0 "${parts[@]}"; }
train "$tmp/train1.png" 40 goods_engine open_wagon_coal open_wagon_coal open_wagon_ore open_wagon_ore log_wagon_iron log_wagon_iron
train "$tmp/train2.png" 80 goods_engine open_wagon_coal open_wagon_ore log_wagon_iron
train "$tmp/train3.png" 80 tank_engine tender_engine goods_engine
magick -background "$card" -gravity west \
  "$(title 'the works tray and the bar (116 and 58 px)' a)" "$tmp/tray.png" "$tmp/bar.png" \
  "$(title 'the trains tray' b)" "$tmp/eng.png" \
  "$(title 'sources: awake, and dormant (dimmed as the game dims a locked thing)' c)" "$tmp/sources.png" \
  "$(title 'new pictures at 58 px' d)" "$tmp/new1.png" "$tmp/new2.png" \
  "$(title 'at 116 px' e)" "$tmp/big.png" \
  "$(title 'the stock strip (32 px): timber, coal, iron; ore, logs, passengers' f)" "$tmp/goods.png" \
  "$(title 'trains from side pictures (40 and 80 px); the three engines' g)" "$tmp/train1.png" "$tmp/train2.png" "$tmp/train3.png" \
  -append -bordercolor "$card" -border 24x18 -quality 92 docs/steps/frames/n3_art_pictures.jpg
echo docs/steps/frames/n3_art_pictures.jpg

# the loops: eight frames each
strips=()
while read -r name kind of; do
  [[ -z "$name" || "$name" == \#* ]] && continue
  [[ -n "${of:-}" ]] && continue          # shares another picture's frames
  [[ -f "$src/$name~0.png" ]] || continue
  fr=("$(button "$name" 108 116)"); for k in 0 1 2 3 4 5 6 7; do fr+=("$(button "$name~$k" 108 116)"); done
  row "$tmp/strip_$name.png" 6 "${fr[@]}"
  strips+=("$(title "$name ($kind): the still, then ~0 .. ~7" "s_$name")" "$tmp/strip_$name.png")
done < tools/pictures/loops.txt
if (( ${#strips[@]} )); then
  magick -background "$card" -gravity west "${strips[@]}" -append -bordercolor "$card" -border 24x18 -quality 90 docs/steps/frames/n3_art_loops.jpg
  echo docs/steps/frames/n3_art_loops.jpg
fi
