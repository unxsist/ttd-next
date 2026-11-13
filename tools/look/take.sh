#!/usr/bin/env bash
# Records a shot list from the look checkout on the build PC and brings back what is needed to judge it:
# the engine's contact sheet, one sheet of frames per shot, and (with --frames) single frames.
#   tools/look/take.sh <label> <shot list name> [--res WxH] [--fps N] [--build] [--tune file] [--frames "t1 t2 ..."] [game args]
# The video stays on the build PC: C:\ttd\captures-look\<label>\capture.mp4
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
source tools/buildpc/ue-common.sh
label="${1:?label}"; list="${2:?shot list name}"; shift 2
res=1280x720; fps=30; build=0; frames=""; pass=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --res) res="$2"; shift ;;
    --fps) fps="$2"; shift ;;
    --build) build=1 ;;
    --frames) frames="$2"; shift ;;
    *) pass+=("$1") ;;
  esac; shift
done
file="game/Content/Data/shots/$list.txt"
[[ -f "$file" ]] || { echo "no shot list $file"; exit 2; }
# The list's length, and where each shot begins.
mapfile -t shots < <(awk '$1 == "shot" { d = 5; for (i = 3; i <= NF; i++) if ($i ~ /^dur=/) { d = substr($i, 5) } printf "%s %.3f %.3f\n", $2, t, d; t += d }' "$file")
total=$(awk '$1 == "shot" { d = 5; for (i = 3; i <= NF; i++) if ($i ~ /^dur=/) { d = substr($i, 5) } t += d } END { printf "%d", t + 0.999 }' "$file")
if [[ $build == 1 ]]; then
  tools/buildpc/ue-cycle.sh "$label" capture "$total" --editor --res "$res" --fps "$fps" "-shotlist=$list" "${pass[@]}" | grep -v "LogWb: Display: LogWb: rail: t=" | tail -25
else
  tools/look/run-nobuild.sh "$label" capture "$total" --res "$res" --fps "$fps" "-shotlist=$list" "${pass[@]}" | grep -v "LogWb: Display: LogWb: rail: t=" | tail -25
fi
out="game/Saved/cycles/$label"; remote="$UE_CAPTURE_DIR/$label"
# One sheet per shot: eight frames across its length.
ps="New-Item -ItemType Directory -Force '$remote/shots' | Out-Null; Remove-Item '$remote/shots/*' -ErrorAction SilentlyContinue; "
n=0
for s in "${shots[@]}"; do
  read -r name start dur <<< "$s"; n=$((n + 1))
  step=$(awk -v d="$dur" 'BEGIN { printf "%.4f", d / 8 }')
  ps+="& ffmpeg -y -loglevel error -ss $start -t $dur -i '$remote/capture.mp4' -vf \"fps=1/$step,scale=640:360:flags=lanczos,tile=4x2\" -frames:v 1 -q:v 4 '$remote/shots/$(printf %02d $n)_$name.jpg'; "
done
for t in $frames; do
  ps+="& ffmpeg -y -loglevel error -ss $t -i '$remote/capture.mp4' -frames:v 1 -q:v 3 '$remote/shots/frame_$t.jpg'; "
done
ue_ps "$ps exit 0" >/dev/null
mkdir -p "$out/shots"
scp -q "buildpc:$remote/shots/*.jpg" "$out/shots/" 2>/dev/null || true
ls "$out/shots"
