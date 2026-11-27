#!/usr/bin/env bash
# s3c-sharp: a before/after pair at 1:1 pixels from two real-time grabs (WbFrameGrab) of the same moment of a script,
# each crop centred on the traced train's vehicles as the game projected them in that frame (grab.csv), so the pair
# shows the same part of the train. Fetches one frame and grab.csv of each from the build PC; writes a JPG.
#   tools/sharp/s3c_pair.sh OUT.jpg FRAME W H "LABEL|CAPTURE|GRAB" "LABEL|CAPTURE|GRAB"
# e.g. tools/sharp/s3c_pair.sh out.jpg 15 640 380 "before|s3c-r2a4-before|p2_wagon_added" "after|s3c-r2a4-after|p2_wagon_added"
set -euo pipefail
out="$1"; frame="$2"; w="$3"; h="$4"; shift 4
tmp="$(mktemp -d "${TMPDIR:-/tmp}/s3cpair-XXXXXX")"; tiles=()
for spec in "$@"; do
  IFS='|' read -r label cap grab <<< "$spec"
  f=$(printf '%s_%04d.png' "$grab" "$frame")
  scp -q "buildpc:C:/ttd/captures/$cap/grab/$grab/$f" "$tmp/$cap.png"
  scp -q "buildpc:C:/ttd/captures/$cap/grab/$grab/grab.csv" "$tmp/$cap.csv"
  # the crop's place in the frame (x0, y0) and the vehicles' screen places (pairs from column 18) on this frame's line
  read -r cx cy < <(python3 - "$tmp/$cap.csv" "$frame" <<'PY'
import sys
rows = [l.strip().split(',') for l in open(sys.argv[1]) if l[0].isdigit()]
r = rows[min(int(sys.argv[2]), len(rows) - 1)]
x0, y0 = float(r[3]), float(r[4]); v = [float(t) for t in r[18:] if t]
xs, ys = v[0::2], v[1::2]
print(int((min(xs) + max(xs)) / 2 - x0), int((min(ys) + max(ys)) / 2 - y0))
PY
)
  magick "$tmp/$cap.png" -crop "${w}x${h}+$((cx - w / 2))+$((cy - h / 2))" +repage \
    -gravity north -background '#1c1c1c' -splice 0x20 -font Adwaita-Sans -fill '#eeeeee' -pointsize 13 -annotate +0+3 "$label" "$tmp/t_$cap.png"
  tiles+=("$tmp/t_$cap.png")
done
magick "${tiles[@]}" -background '#1c1c1c' -splice 6x0 +append -quality 90 "$out"
rm -rf "$tmp"
echo "$out"
