#!/usr/bin/env bash
# popin: frame-to-frame change of a capture (mean luma of |frame - previous|), to find pops in motion: a pop is a spike
# over its neighbours. tools/popin/diffs.sh <label>  -> prints "frame value" lines (60 fps).
set -euo pipefail
ssh buildpc "ffmpeg -loglevel error -i C:/ttd/captures/$1/capture.mp4 -vf \"scale=860:360,tblend=all_mode=difference,signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=C\\\\:/ttd/popin/$1_diff.txt\" -f null -" 2>&1 | grep -v -i "post-quantum\|store now\|server may need" || true
ssh buildpc "type C:\\ttd\\popin\\$1_diff.txt" | tr -d "\r" | awk '/^frame:/{split($2,a,":"); f=a[2]} /YAVG/{split($0,b,"="); print f, b[2]}'
