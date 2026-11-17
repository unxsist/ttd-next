#!/usr/bin/env bash
# popin (night 5): before/after clips and frames from two capture runs of the same shot list (tools/popin/shots_*.txt).
#   tools/popin/clips.sh <before-label> <after-label> <name> <start_s> <len_s> [still_s...]
# Clip: C:\ttd\popin\<name>.mp4 on the build PC (before on top, after below, 1720x720 each; it stays there: no videos on the small machine).
# Frames: build/frames/night5_popin_<name>_<t>.jpg (before | after side by side, 2 x 1280 wide).
set -euo pipefail
b="$1"; a="$2"; name="$3"; ss="$4"; len="$5"; shift 5
cap='C:/ttd/captures'
ssh buildpc "if not exist C:\\ttd\\popin mkdir C:\\ttd\\popin" >/dev/null 2>&1 || true
ssh buildpc "ffmpeg -y -loglevel error -ss $ss -t $len -i $cap/$b/capture.mp4 -ss $ss -t $len -i $cap/$a/capture.mp4 -filter_complex \"[0:v]scale=1720:-2[t];[1:v]scale=1720:-2[u];[t][u]vstack\" -c:v h264_amf -b:v 14M -an C:/ttd/popin/$name.mp4" 2>&1 | grep -v -i "post-quantum\|store now\|server may need" || true
out="$(cd "$(dirname "$0")/../.." && pwd)/build/frames"
for t in "$@"; do
  f="night5_popin_${name}_${t//./_}.jpg"
  ssh buildpc "ffmpeg -y -loglevel error -ss $t -i $cap/$b/capture.mp4 -ss $t -i $cap/$a/capture.mp4 -filter_complex \"[0:v]scale=1280:-2[t];[1:v]scale=1280:-2[u];[t][u]hstack\" -frames:v 1 -q:v 4 C:/ttd/popin/$f" 2>&1 | grep -v -i "post-quantum\|store now\|server may need" || true
  scp -q "buildpc:C:/ttd/popin/$f" "$out/$f" && echo "$out/$f"
done
ssh buildpc "dir C:\\ttd\\popin\\$name.mp4" 2>/dev/null | grep -i "$name" || true
