#!/usr/bin/env bash
# Builds the named textures on the build PC and makes one review image each: art/out/world/<name>_check.jpg
# (left: the albedo tiled 3 x 3; middle: 2 x 2 under a raking light through the derived normal map; right: the seams at
# full size, as a cross through the middle).
#   art/tools/world_check.sh NAME ...
set -u
cd "$(dirname "$0")/../.."
python3 art/tools/world_lib.py sync >/dev/null
tools/buildpc/bl.sh world art/tools/world_textures.py "$@" 2>&1 | grep -E "^built|^index|^sheet|Error|error|Traceback|File " 
python3 art/tools/world_lib.py sync >/dev/null
for n in "$@"; do
  case "$n" in --*) continue;; esac
  [ -f art/out/world/${n}_tile3.jpg ] && magick art/out/world/${n}_tile3.jpg -resize 800x800 \( art/out/world/${n}_lit.jpg -resize 800x800 \) \( art/out/world/${n}_seam.jpg -resize 800x800 \) +append -quality 88 art/out/world/${n}_check.jpg
done
