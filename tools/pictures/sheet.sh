#!/usr/bin/env bash
# Review sheets of the picture atlas at real size (art-icons, the notes of step 2a-pictures):
#   tools/pictures/sheet.sh              (reads what ships: game/Content/Ui/pictures.bin, through unpack.py)
# 1. docs/steps/frames/n2_pictures_sheet.jpg: every picture on the light card, at the bar's 58 px and the tray's
#    116 px, the vehicles as trains from their side pictures, a locked (dimmed) row.
# 2. docs/steps/frames/n2_pictures_on_frame.jpg: the pictures on a real game frame (the mock-up's own background,
#    art/2d/ui2/look_light/ref_world.png, 2580 x 1080) at the mock-up's places and sizes, over the mock-up for comparison.
# Each picture is scaled as the game does it (FWbUiPictures::Raster: the atlas's master, an area filter to the exact
# size, a light unsharp mask; the dimmed variant greyed and lightened). The cards and buttons here are plain
# rectangles standing in for the interface's engine styling; only the pictures are the point. ImageMagick only.
set -euo pipefail
cd "$(dirname "$0")/../.."
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
src="$tmp/atlas"; python3 tools/pictures/unpack.py "$src" >/dev/null
font="game/Content/Ui/Fonts/Inter-Medium.ttf"
card='#f4efe4'; btn='#e9e2d3'; ink='#3a2f26'

# pic <name> <height px> [dim] -> path of the scaled picture (width follows the aspect)
pic() {
  local n="$1" h="$2" dim="${3:-}" out="$tmp/$1_$2${3:+_d}.png" f="$src/$1.png" w
  [[ -f "$out" ]] && { echo "$out"; return; }
  if [[ ! -f "$f" ]]; then magick -size "${h}x${h}" xc:'#c9b9a0' -alpha set -channel A -evaluate set 70% +channel "$out"; echo "$out"; return; fi
  local look=()   # the atlas's masters already carry pack.py's look
  if [[ "$n" == side_* ]]; then w=$(( h * 256 / 144 )); magick "$f" -resize 256x144! "${look[@]}" "$tmp/m.png"; else w=$h; magick "$f" -resize 256x256! "${look[@]}" "$tmp/m.png"; fi
  magick "$tmp/m.png" -filter box -resize "${w}x${h}!" -unsharp 0x0.8+0.35+0 "$out"
  if [[ -n "$dim" ]]; then
    magick "$out" \( +clone -alpha off -colorspace gray -evaluate multiply 0.45 -evaluate add 50% \) +swap -compose copy-opacity -composite \
      -alpha set -channel A -evaluate multiply 0.8 +channel "$out"
  fi
  echo "$out"
}

# a button: the picture centred in a rounded tile of size b
button() {  # <name> <pic px> <button px> [dim]
  local n="$1" p="$2" b="$3" dim="${4:-}" out="$tmp/btn_$1_$2_${3}${4:+_d}.png"
  magick -size "${b}x${b}" xc:none -fill "$btn" -draw "roundrectangle 0,0,$((b-1)),$((b-1)),6,6" \
    "$(pic "$n" "$p" "$dim")" -gravity center -composite "$out"
  echo "$out"
}

labelled() {  # <name> <pic px> <button px> -> button with the name under it
  local out="$tmp/lab_$1_$2.png"
  magick "$(button "$1" "$2" "$3")" -background none -fill "$ink" -font "$font" -pointsize 10 -gravity center \
    label:"$1" -append "$out"
  echo "$out"
}

row() {  # <out> <gap> files... : left to right, bottoms aligned
  local out="$1" gap="$2"; shift 2
  magick -background none "$@" -gravity south +smush "$gap" +repage "$out"
}

names=$(grep -v '^#' tools/pictures/names.txt | awk '$1!="alias" && NF>=3 {print $1}')
sq=$(echo "$names" | grep -v '^side_')

# ---- sheet 1: the light card
rows=()
i=0; line=()
for n in $sq; do
  line+=("$(labelled "$n" 58 66)")
  if (( ${#line[@]} == 13 )); then row "$tmp/r$i.png" 10 "${line[@]}"; rows+=("$tmp/r$i.png"); i=$((i+1)); line=(); fi
done
(( ${#line[@]} )) && { row "$tmp/r$i.png" 10 "${line[@]}"; rows+=("$tmp/r$i.png"); i=$((i+1)); }
# the tray's tiles at twice the size
tray=(); for n in pic_sawmill pic_camp pic_sig_block pic_sig_path pic_veh_tank_engine pic_veh_tender_engine pic_station_small; do tray+=("$(button "$n" 116 124)"); done
for n in pic_brickworks pic_ironworks node_next_age; do tray+=("$(button "$n" 116 124 dim)"); done
row "$tmp/tray.png" 12 "${tray[@]}"
# trains from side pictures at the panel's height (40) and twice that, edge to edge
train() {  # <out> <h> names...
  local out="$1" h="$2"; shift 2; local fs=()
  for n in "$@"; do fs+=("$(pic "side_veh_$n" "$h")"); done
  magick -background none "${fs[@]}" +append "$out"
}
train "$tmp/t1.png" 40 tank_engine coach coach coach
train "$tmp/t2.png" 40 tender_engine log_wagon_loaded log_wagon_loaded open_wagon_loaded covered_van
train "$tmp/t3.png" 80 tank_engine log_wagon_loaded log_wagon open_wagon
train "$tmp/t4.png" 80 tender_engine coach covered_van open_wagon_loaded
row "$tmp/trains_a.png" 40 "$tmp/t1.png" "$tmp/t2.png"
# goods chips at the stock strip's size
chips=(); for n in good_logs good_timber good_coal good_iron good_bricks; do chips+=("$(pic "$n" 32)"); done
row "$tmp/chips.png" 26 "${chips[@]}"
# the one-colour symbols from icons.bin at 14 and 20 px, the new ones (2a) beside existing ones, charcoal on the card
python3 - "$tmp/sym" <<'PY'
import json, os, struct, sys, zlib
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
names = json.load(open("game/Content/Ui/tokens.json"))["icons"]["names"]
b = open("game/Content/Ui/icons.bin", "rb").read()
n, c, _ = struct.unpack("<III", b[4:16]); px = zlib.decompress(b[16:])
for w in "stop speed flame weight full_load non_stop pause play eye lock time arrow_right replace clone".split():
    i = names.index(w)
    open(os.path.join(out, w + ".pgm"), "wb").write(b"P5 %d %d 255\n" % (c, c) + px[i * c * c:(i + 1) * c * c])
PY
symrow() {  # <px> -> a row of symbols at that size
  local s="$1" fs=()
  for w in stop speed flame weight full_load non_stop pause play eye lock time arrow_right replace clone; do
    magick "$tmp/sym/$w.pgm" -filter box -resize "${s}x${s}" "$tmp/m.png"
    magick -size "${s}x${s}" xc:"$ink" "$tmp/m.png" -compose copy-opacity -composite -background none -gravity center -extent $((s + 14))x$((s + 6)) "$tmp/s_${w}_$s.png"
    fs+=("$tmp/s_${w}_$s.png")
  done
  magick -background none "${fs[@]}" +append "$tmp/sym_$s.png"
}
symrow 14; symrow 20
magick -background none "$tmp/sym_20.png" "$tmp/sym_14.png" -gravity west -append \
  \( -background none -fill "$ink" -font "$font" -pointsize 10 label:"new: stop speed flame weight full_load non_stop   |   existing: pause play eye lock time arrow_right replace clone   (20 and 14 px)" \) -append +repage "$tmp/syms.png"
magick -background "$card" "${rows[@]}" "$tmp/tray.png" "$tmp/trains_a.png" "$tmp/t3.png" "$tmp/t4.png" "$tmp/chips.png" "$tmp/syms.png" \
  +repage -gravity northwest -splice 0x18 -append +repage -bordercolor "$card" -border 24 -flatten -quality 92 docs/steps/frames/n2_pictures_sheet.jpg

# ---- sheet 2: on a real game frame at the mock-up's places (2580 x 1080)
frame=art/2d/ui2/look_light/ref_world.png
bar=(); for n in pic_track pic_station pic_depot pic_signal pic_bridge pic_tunnel pic_works pic_trains pic_land; do bar+=("$(button "$n" 56 58)"); done
row "$tmp/bar.png" 4 "${bar[@]}"
tr2=(); tr2+=("$(button pic_sawmill 100 106)" "$(button pic_camp 100 106)" "$(button pic_brickworks 100 106 dim)" "$(button pic_ironworks 100 106 dim)")
row "$tmp/tray2.png" 6 "${tr2[@]}"
train "$tmp/ptrain.png" 38 tank_engine coach coach coach
o1="$(pic pic_station_small 58)"; o2="$(pic pic_station_small 58)"
gc="$(pic node_engine 104 dim)"
g1="$(pic good_logs 34)"; g2="$(pic good_timber 34)"; g3="$(pic good_coal 34)"
magick "$frame" \
  -fill "$card" -draw "roundrectangle 905,1000,1675,1068,7,7" "$tmp/bar.png" -geometry +914+1005 -composite \
  -fill "$card" -draw "roundrectangle 1093,880,1585,996,7,7" "$tmp/tray2.png" -geometry +1100+885 -composite \
  -fill "$card" -draw "roundrectangle 2236,271,2561,677,7,7" "$tmp/ptrain.png" -geometry +2246+300 -composite \
  "$o1" -geometry +2254+496 -composite "$o2" -geometry +2254+543 -composite \
  -fill "$card" -draw "roundrectangle 16,935,330,1068,7,7" "$gc" -geometry +28+950 -composite \
  -fill "$card" -draw "roundrectangle 24,20,160,74,7,7" "$g1" -geometry +36+30 -composite \
  -fill "$card" -draw "roundrectangle 172,20,298,74,7,7" "$g2" -geometry +184+30 -composite \
  -fill "$card" -draw "roundrectangle 310,20,436,74,7,7" "$g3" -geometry +322+30 -composite \
  "$tmp/ours.png"
magick art/2d/ui2/look_light/ui2_light.png -resize 2580x1080! "$tmp/mock.png"
# full frame (ours) and, under it, the mock-up's bar and panel regions beside ours at 1:1
magick "$tmp/mock.png" -crop 1000x260+800+820 +repage "$tmp/mb.png"; magick "$tmp/ours.png" -crop 1000x260+800+820 +repage "$tmp/ob.png"
magick "$tmp/mock.png" -crop 360x440+2220+250 +repage "$tmp/mp.png"; magick "$tmp/ours.png" -crop 360x440+2220+250 +repage "$tmp/op.png"
magick "$tmp/mock.png" -crop 460x160+0+0 +repage "$tmp/ms.png"; magick "$tmp/ours.png" -crop 460x160+0+0 +repage "$tmp/os.png"
magick -background '#222' \( "$tmp/mb.png" "$tmp/ob.png" -smush 6 \) \( "$tmp/mp.png" "$tmp/op.png" +smush 6 \) \( "$tmp/ms.png" "$tmp/os.png" -smush 6 \) -gravity north +smush 12 "$tmp/cmp.png"
magick -background '#222' "$tmp/ours.png" "$tmp/cmp.png" -gravity northwest -smush 12 -quality 90 docs/steps/frames/n2_pictures_on_frame.jpg
echo "docs/steps/frames/n2_pictures_sheet.jpg docs/steps/frames/n2_pictures_on_frame.jpg"
