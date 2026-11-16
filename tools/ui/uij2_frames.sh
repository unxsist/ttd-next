#!/usr/bin/env bash
# Direction J2: the game's stills beside the concept, small, for build/frames/uij2_*.jpg.
#   tools/ui/uij2_frames.sh <game still 2560x1440 of the calm HUD with cards and a selection card> <name> [concept]
# Writes uij2_<name>_side.jpg (concept left, game right, 2 x 1280) and four crops at full size, concept above game:
# the top strip, the dock with its cards, the selection card, the mini-map. A plain still: uij2_<name>.jpg (1600 wide).
set -euo pipefail
cd "$(dirname "$0")/../.."
game="${1:?still}"; name="${2:?name}"
concept="${3:-art/2d/ui/direction_j2_modern_compact/ui_direction_j2_modern_compact.png}"
out=build/frames; tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
magick "$concept" -resize 2560x1440! "$tmp/c.png"
magick "$game" -resize 2560x1440! "$tmp/g.png"
if [[ "${3:-}" == plain || "${UIJ2_PLAIN:-0}" == 1 ]]; then magick "$tmp/g.png" -resize 1600x -quality 80 "$out/uij2_$name.jpg"; exit 0; fi
magick "$tmp/c.png" "$tmp/g.png" -resize 1280x +append -quality 80 "$out/uij2_${name}_side.jpg"
crop() { magick "$tmp/c.png" -crop "$2" +repage "$tmp/a.png"; magick "$tmp/g.png" -crop "$2" +repage "$tmp/b.png"
  magick "$tmp/a.png" "$tmp/b.png" -append -quality 82 "$out/uij2_${name}_$1.jpg"; }
crop top 2560x110+0+0
crop dock 1200x420+680+1020
crop card 620x560+0+880
crop map 480x420+2080+1020
