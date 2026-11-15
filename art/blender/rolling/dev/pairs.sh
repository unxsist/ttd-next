#!/usr/bin/env bash
# Before/after sheet from lineup frames:  dev/pairs.sh <out.jpg> "<before.jpg>|<after.jpg>|<label>" ...
# (small machine, ImageMagick). Each row: before left, after right, label on top; the sheet is resized to 2000 px wide.
set -euo pipefail
out="$1"; shift
tmp=$(mktemp -d)
i=0
for spec in "$@"; do
  IFS='|' read -r a b t <<< "$spec"
  i=$((i + 1))
  for k in a b; do
    f=${!k}
    lab=$([ $k = a ] && echo "BEFORE  $t" || echo "AFTER  $t")
    if [ -f "$f" ]; then
      magick "$f" -resize 980x410^ -gravity center -extent 980x410 -gravity northwest -fill white -undercolor '#000000a0' -pointsize 20 -annotate +8+6 "$lab" "$tmp/$(printf %02d $i)$k.jpg"
    else
      magick -size 980x410 xc:'#222' -gravity center -fill '#aaa' -pointsize 22 -annotate +0+0 "$lab (new: no before)" "$tmp/$(printf %02d $i)$k.jpg"
    fi
  done
done
magick montage "$tmp"/*.jpg -tile 2x -geometry +4+4 -background '#111' "$tmp/sheet.jpg"
magick "$tmp/sheet.jpg" -resize 2000x -quality 74 "$out"
rm -rf "$tmp"
ls -la "$out"
