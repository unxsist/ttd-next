#!/usr/bin/env bash
# Old against new: one review sheet of retaken textures, each as a pair of 3 x 3 tilings (the first library's texture on the
# left, the photo retake on the right), labelled with the size one tile covers. A texture with no predecessor (a _detail
# tile) is shown alone. The old tilings were kept in art/out/world/old/ before the first retake was built; the new ones are
# written by every build (art/out/world/<name>_tile3.jpg).
#   art/tools/world_compare.sh SHEET name ...     ->  docs/art/review/world/retake_SHEET.jpg (under 400 KB)
set -eu
cd "$(dirname "$0")/../.."
sheet="$1"; shift
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
FONT=$(fc-match -f "%{file}" sans)
cell=520; i=0; rows=()
size_of() { python3 - "$1" "$2" <<'PY'
import json, sys
name, which = sys.argv[1], sys.argv[2]
m = json.load(open(f"art/2d/world/{name}/meta.json"))
c = (m.get("first_take") or {}).get("covers_m") if which == "old" else (m.get("built") or {}).get("covers_m")
print("?" if not c else (f"{c[0]:.2f} m" if abs(c[0] - c[1]) < 0.005 else f"{c[0]:.2f} x {c[1]:.2f} m"))
PY
}
lab() { magick "$1" -resize ${cell}x${cell}! -type TrueColor -background '#1c1c1c' -fill '#e8e8e8' -font "$FONT" -pointsize 17 -gravity south -splice 0x30 -annotate +0+6 "$2" -define png:color-type=2 "$3"; }
pair=()
for n in "$@"; do
  new=art/out/world/${n}_tile3.jpg; old=art/out/world/old/${n}_tile3.jpg
  [ -f "$new" ] || { echo "no build of $n"; continue; }
  if [ -f "$old" ] && [ -f "art/2d/world/$n/meta.json" ] && grep -q '"first_take"' "art/2d/world/$n/meta.json"; then
    lab "$old" "$n  OLD  3 x 3 tiles of $(size_of "$n" old)" "$tmp/a.png"
  else
    magick -size ${cell}x$((cell + 30)) xc:'#1c1c1c' -fill '#8a8a8a' -font "$FONT" -pointsize 17 -gravity center -annotate +0+0 "new in the library\n(no predecessor)" -type TrueColor -define png:color-type=2 "$tmp/a.png"
  fi
  lab "$new" "$n  NEW  3 x 3 tiles of $(size_of "$n" new)" "$tmp/b.png"
  magick "$tmp/a.png" "$tmp/b.png" -background '#1c1c1c' +smush 6 "$tmp/p$i.png"
  pair+=("$tmp/p$i.png"); i=$((i + 1))
  if [ ${#pair[@]} = 2 ]; then magick "${pair[@]}" -background '#1c1c1c' +smush 26 "$tmp/r$i.png"; rows+=("$tmp/r$i.png"); pair=(); fi
done
[ ${#pair[@]} = 1 ] && { magick "${pair[0]}" -background '#1c1c1c' -gravity west -extent $((cell * 4 + 38))x "$tmp/r$i.png"; rows+=("$tmp/r$i.png"); }
[ ${#rows[@]} -gt 0 ] || { echo "nothing to show"; exit 1; }
mkdir -p docs/art/review/world
magick "${rows[@]}" -background '#1c1c1c' -smush 14 -bordercolor '#1c1c1c' -border 12 -resize '2000x>' -define jpeg:extent=390kb "docs/art/review/world/retake_$sheet.jpg"
ls -la "docs/art/review/world/retake_$sheet.jpg"
