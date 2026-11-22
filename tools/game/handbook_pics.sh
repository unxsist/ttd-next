#!/usr/bin/env bash
# The handbook's pictures: the hb_*.jpg stills of a run of tools/game/scripts/handbook_pics.txt, each cropped to 16:9
# round its middle and scaled to 768 x 432, into game/Content/Ui/Handbook/ (small JPGs, committed: the handbook ships
# them). Never drawn: every picture is a still from the game camera.
#   tools/game/handbook_pics.sh <run label>
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
src="$repo/art/out/game/${1:?run label}"; if [[ -d "$src/ui" ]]; then src="$src/ui"; fi
dst="$repo/game/Content/Ui/Handbook"
mkdir -p "$dst"
for f in "$src"/hb_*.jpg; do
  [[ -f "$f" ]] || continue
  wh=$(magick identify -format '%w %h' "$f"); w=${wh% *}; h=${wh#* }
  cw=$(( h * 16 / 9 )); (( cw > w )) && cw=$w
  ch=$(( cw * 9 / 16 ))
  magick "$f" -gravity center -crop "${cw}x${ch}+0+0" +repage -resize 768x432 -strip -quality 84 "$dst/$(basename "$f")"
  echo "$(basename "$f"): $(du -k "$dst/$(basename "$f")" | cut -f1) KB"
done
