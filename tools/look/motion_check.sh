#!/usr/bin/env bash
# Looks for pops and flicker in a take by numbers: the change from each frame to the next, per shot.
# A cut shows as one large step at a shot's first frame; anything else that stands far above its
# shot's own level is a pop (something appearing, a light jumping, a puff of steam snapping in).
#   tools/look/motion_check.sh <take label> [file name, default capture.mp4]
# Prints, per shot: the usual frame-to-frame change, the largest, and the times of the outliers.
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
label="${1:?take label}"; file="${2:-capture.mp4}"; tmp=$(mktemp)
tools/buildpc/brun.sh "Set-Location '$UE_CAPTURE_DIR/$label'; & ffmpeg -hide_banner -nostats -loglevel error -y -i '$file' -vf 'scale=320:180,signalstats,metadata=print:key=lavfi.signalstats.YDIF:file=ydif.txt' -an -f null -" >/dev/null
scp -q "buildpc:$UE_CAPTURE_DIR/$label/ydif.txt" "$tmp"
python3 - "$tmp" game/Content/Data/shots/film.txt <<'PY'
import re, sys
times, vals, t = [], [], None
for line in open(sys.argv[1], errors="ignore"):
    m = re.search(r"pts_time:([0-9.]+)", line)
    if m: t = float(m.group(1))
    m = re.search(r"YDIF=([0-9.]+)", line)
    if m and t is not None: times.append(t); vals.append(float(m.group(1)))
shots, s = [], 0.0
for line in open(sys.argv[2]):
    tok = line.split("#")[0].split()
    if len(tok) >= 2 and tok[0] == "shot":
        d = next((float(k[4:]) for k in tok[2:] if k.startswith("dur=")), 5.0)
        shots.append((tok[1], s, s + d)); s += d
print(f"{len(vals)} frames")
for name, a, b in shots:
    seg = [(t, v) for t, v in zip(times, vals) if a + 0.12 <= t < b - 0.02]
    if not seg: continue
    vs = sorted(v for _, v in seg); med = vs[len(vs) // 2]; p95 = vs[int(len(vs) * 0.95)]
    out = [(t, v) for t, v in seg if v > max(med * 4.0, p95 * 1.8, med + 1.5)]
    marks = ", ".join(f"{t - a:.2f}s ({v:.1f})" for t, v in out[:8])
    print(f"{name:14s} usual {med:5.2f}  95% {p95:5.2f}  max {vs[-1]:6.2f}  outliers: {marks if out else 'none'}")
PY
rm -f "$tmp"
