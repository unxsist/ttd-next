#!/usr/bin/env bash
# Copies review renders from art/out/flora into docs/art/review/flora as JPGs of 1280 px under 400 KB.
#   art/blender/flora/review_images.sh <src.jpg>:<dest name without .jpg> [...]      (src relative to art/out/flora)
cd "$(dirname "$0")/../../.."
mkdir -p docs/art/review/flora
for spec in "$@"; do
  src="art/out/flora/${spec%%:*}"; dst="docs/art/review/flora/${spec##*:}.jpg"
  [[ -f "$src" ]] || { echo "missing $src"; continue; }
  for q in 88 82 76 70 62; do
    magick "$src" -resize 1280x -quality $q "$dst"
    [[ $(stat -c %s "$dst") -lt 400000 ]] && break
  done
  echo "$dst $(stat -c %s "$dst")"
done
