#!/bin/bash
# Builds the ships' texture atlases from the 2D GPT image panels (art/2d/pass5/ships/). Derived maps: not in git;
# bl.sh uploads them from art/blender/ships/tex/. Run on the small machine (ImageMagick) before exporting the narrowboat.
set -euo pipefail
cd "$(dirname "$0")/../../2d/pass5/ships"
out=../../../blender/ships/tex
mkdir -p "$out"
t=$(mktemp -d)
trimc() { magick "$1" -crop "$2" +repage -fuzz 7% -trim +repage "$3"; }
trimc nb_castles/nb_castles.png 50%x100%+0+0 $t/castle_l.png
trimc nb_castles/nb_castles.png 50%x100%+768+0 $t/castle_r.png
trimc nb_doors/nb_doors.png 50%x100%+0+0 $t/door_l.png
trimc nb_doors/nb_doors.png 50%x100%+627+0 $t/door_r.png
trimc nb_letter_1/nb_letter_1.png 100%x100%+0+0 $t/letter1.png
trimc nb_letter_2/nb_letter_2.png 100%x100%+0+0 $t/letter2.png
trimc nb_border/nb_border.png 100%x33%+0+0 $t/border.png
# 2048 x 2048: castles 2 x (1024 x 1024) on top; doors 2 x (512 x 1024) bottom left; letter panels 1024 x 256 twice and the
# border strip 1024 x 96 bottom right. The panel's own aspect is restored by the geometry it is mapped onto.
magick -size 2048x2048 xc:'#2e3a2c' \
  \( $t/castle_l.png -resize 1008x1008! \) -geometry +8+8 -composite \
  \( $t/castle_r.png -resize 1008x1008! \) -geometry +1032+8 -composite \
  \( $t/door_l.png -resize 496x1008! \) -geometry +8+1032 -composite \
  \( $t/door_r.png -resize 496x1008! \) -geometry +520+1032 -composite \
  \( $t/letter1.png -resize 1008x248! \) -geometry +1032+1032 -composite \
  \( $t/letter2.png -resize 1008x248! \) -geometry +1032+1296 -composite \
  \( $t/border.png -resize 1008x88! \) -geometry +1032+1560 -composite \
  -depth 8 "$out/nb_atlas.png"
rm -rf $t
echo "$out/nb_atlas.png"

# The container lines' 40 ft sides (2d's box_<line> sheets, the upper panel), one per row of 1600 x 340, in this order:
# orvane (rust red), castellan (blue), hartland (green), merrow (teal), brightsea (orange), caskie (grey, cropped by hand).
t=$(mktemp -d)
for b in orvane castellan hartland merrow brightsea; do
  magick box_$b/box_$b.png -crop 100%x50%+0+0 +repage -fuzz 7% -trim +repage -shave 4x4 $t/$b.png
done
magick box_caskie/box_caskie.png -crop 1455x344+41+150 +repage -shave 4x4 $t/caskie.png
args=()
y=4
for b in orvane castellan hartland merrow brightsea caskie; do
  args+=( \( $t/$b.png -resize 1600x332! \) -geometry +4+$y -composite )
  y=$((y + 340))
done
magick -size 2048x2048 xc:'#505050' "${args[@]}" -depth 8 "$out/box_atlas.png"
rm -rf $t
echo "$out/box_atlas.png"
