#!/usr/bin/env bash
# Review sheets of the menus from the proof runs (art/out/ui/ue/menus1, menus2, slice2): small JPGs for docs/review/ue-ui.
#   tools/ui/ue_review_menus.sh
set -euo pipefail
cd "$(dirname "$0")/../.."
out=docs/review/ue-ui
sheet() { # name, then frames (label/file without .jpg)
  local name=$1; shift
  uv run --quiet --with pillow python - "$out/$name.jpg" "$@" <<'PY'
import sys
from PIL import Image
dst, frames = sys.argv[1], sys.argv[2:]
ims = [Image.open(f"art/out/ui/ue/{f}.jpg").convert("RGB") for f in frames]
w = 1280
ims = [im.resize((w, round(im.height * w / im.width)), Image.LANCZOS) for im in ims]
cols = 2 if len(ims) > 1 else 1
rows = (len(ims) + cols - 1) // cols
h = ims[0].height
sheet = Image.new("RGB", (w * cols + 8 * (cols - 1), h * rows + 8 * (rows - 1)), (18, 20, 24))
for i, im in enumerate(ims):
    sheet.paste(im, ((i % cols) * (w + 8), (i // cols) * (h + 8)))
sheet.save(dst, quality=84)
print(dst, sheet.size)
PY
}
sheet menus_main_settings menus1/m01_main_first menus1/m02_credits menus1/m04_settings_graphics menus1/m07_settings_controls
sheet menus_newgame_pause_save menus2/m11_newgame_county menus2/m13_newgame_sandbox menus2/m16_pause menus2/m17_save
[[ -f art/out/ui/ue/menus2/m21_loaded.jpg ]] && sheet menus_game_loaded menus2/m15_in_game menus2/m19_main_with_saves menus2/m21_loaded menus2/m22_continued
[[ -f art/out/ui/ue/slice2/s08_colliery.jpg ]] && sheet slice2_trains_freight slice2/s01_undo_tip slice2/s05_in_the_depot slice2/s08_colliery slice2/s09_depot_wagons
exit 0
