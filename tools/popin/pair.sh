#!/usr/bin/env bash
# popin: frames N-1 and N of a capture and their difference (x4), side by side, to see what popped.
#   tools/popin/pair.sh <label> <frame> <out.jpg> [scale width, default 1720]
set -euo pipefail
l="$1"; n="$2"; out="$3"; w="${4:-1720}"; p=$((n-1))
ssh buildpc "ffmpeg -y -loglevel error -i C:/ttd/captures/$l/capture.mp4 -vf \"select='eq(n\\,$p)+eq(n\\,$n)',scale=$w:-2,split[a][b];[b]tblend=all_mode=difference,lutrgb=r=val*4:g=val*4:b=val*4[d];[a][d]hstack\" -fps_mode passthrough -frames:v 1 -q:v 3 C:/ttd/popin/pair.jpg" 2>&1 | grep -v -i "post-quantum\|store now\|server may need" || true
scp -q "buildpc:C:/ttd/popin/pair.jpg" "$out"
