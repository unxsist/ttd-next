#!/usr/bin/env bash
# ui-alive: cuts the films of a run of tools/game/scripts/n3_alive.txt (C:\ttd\captures\<label>\film\<clip>_0000.jpg ...
# on the build PC, 3440 x 1440, 60 a second) into small clips and rows of frames with the build PC's ffmpeg, and pulls them back.
# The frames themselves stay on the build PC.
#   tools/game/alive_clips.sh <label> [out-dir]        (default out-dir: art/out/game/<label>-clips)
# Per clip one or more cuts: name, crop W:H:X:Y, the clip's height in pixels, and for the row: first frame, step, count.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/../buildpc/ue-common.sh"
label="${1:?label}"; out="${2:-$UE_REPO/art/out/game/$label-clips}"
mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
cuts=(
  "bar bar 1300:330:1070:1110 330 14 6 12"
  "bar bar_tray 1300:330:1070:1110 330 96 5 12"
  "bar bar_lock 1300:330:1070:1110 330 262 3 12"
  "goods goods 1900:860:0:0 430 40 8 12"
  "goods goods_chip 560:150:0:0 150 60 4 16"
  "pay pay 1900:860:0:0 430 10 6 12"
  "cheer cheer_deed 560:260:0:1180 260 8 4 12"
  "cheer cheer_first 300:300:3140:0 300 80 5 12"
  "node node 2100:520:0:920 390 8 16 12"
  "node node_wake 700:330:1070:1110 330 150 5 12"
  "age age 1400:900:1020:120 450 8 18 12"
  "live live 470:300:2960:1060 300 0 24 10"
  "title settings 1000:900:1220:270 450 4 5 12"
)
ps="\$ff = (Get-Command ffmpeg -ErrorAction SilentlyContinue).Source; if (-not \$ff) { \$ff = (Get-ChildItem 'C:\\Program Files\\ffmpeg*','C:\\ffmpeg*','C:\\Tools\\ffmpeg*' -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).FullName }
\$film = '$remote/film' -replace '/', '\\'; \$o = '$remote/clips' -replace '/', '\\'; New-Item -ItemType Directory -Force \$o | Out-Null
"
for c in "${cuts[@]}"; do
  read -r clip name crop h first step count <<< "$c"
  ps+="
if (Test-Path \"\$film\\${clip}_0000.jpg\") {
  & \$ff -hide_banner -loglevel error -y -framerate 60 -i \"\$film\\${clip}_%04d.jpg\" -vf \"crop=$crop,scale=-2:$h\" -c:v libx264 -crf 27 -preset slow -pix_fmt yuv420p \"\$o\\n3_alive_$name.mp4\"
  & \$ff -hide_banner -loglevel error -y -start_number $first -i \"\$film\\${clip}_%04d.jpg\" -vf \"crop=$crop,select='not(mod(n\\,$step))',scale=-2:$((h*2/3)),tile=$((count/2))x2:padding=3:color=white\" -frames:v 1 -q:v 4 \"\$o\\n3_alive_${name}_row.jpg\"
  '$name: ' + (Get-ChildItem \"\$film\\${clip}_*.jpg\").Count + ' frames'
} else { '$name: no frames' }"
done
ue_ps "$ps"
scp -q "buildpc:$remote/clips/*" "$out/" 2>/dev/null || true
ls -la "$out"
