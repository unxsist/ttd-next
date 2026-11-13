#!/usr/bin/env bash
# Makes the review images of one batch and puts them in docs/art/review/world/ (each under 400 KB):
#   <batch>_sheet.jpg     every accepted texture of the batch tiled 2 x 2, labelled with the size one tile covers
# <batch>_gamecam.jpg the same textures on true-scale samples from the game camera, in the spring sun (Cycles on the build PC)
#   art/tools/world_sheets.sh terrain|building|railway_nature|worn|water [name ...]
# Without names it takes the batch's large tiles (the close-up `_detail` tiles of the ground are left out: they are shown
# laid over their large tiles by world_ground.py).
set -eu
cd "$(dirname "$0")/../.."
b="$1"; shift
python3 art/tools/world_lib.py sync >/dev/null
if [ $# -gt 0 ]; then names="$*"; else
  names=$(python3 -c "
import json
print(' '.join(e['name'] for e in json.load(open('art/2d/world/index.json'))['textures'] if e['batch'] == '$b' and not e.get('detail_of')))")
fi
tools/buildpc/bl.sh world art/tools/world_textures.py --sheet="$b:$(echo $names | tr ' ' ',')" 2>&1 | grep -E "^built|^index|^sheet|Error|Traceback|File " || true
tools/buildpc/bl.sh world art/tools/world_review.py "$b" $names 2>&1 | grep -E "^review|Error|Traceback|File |line " || true
python3 art/tools/world_lib.py sync >/dev/null
mkdir -p docs/art/review/world
[ -f art/out/world/sheet_$b.jpg ] && magick art/out/world/sheet_$b.jpg -resize '1800x>' -define jpeg:extent=390kb docs/art/review/world/${b}_sheet.jpg
[ -f art/out/world/review_$b.jpg ] && magick art/out/world/review_$b.jpg -resize '1920x>' -define jpeg:extent=390kb docs/art/review/world/${b}_gamecam.jpg
ls -la docs/art/review/world/${b}_*.jpg
