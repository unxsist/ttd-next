#!/usr/bin/env bash
# ui-alive: cuts the films of a run of tools/game/scripts/n3_alive.txt (C:\ttd\captures\<label>\film\<clip>_0000.jpg ...
# on the build PC, 3440 x 1440, 60 a second, every still one step) into small clips and rows of frames with the build PC's ffmpeg,
# and pulls them back. The frames themselves stay on the build PC.
#   tools/game/alive_clips.sh <label> [out-dir]        (default out-dir: art/out/game/<label>-clips)
# Per cut: the film, the name, the crop W:H:X:Y, then either "clip HEIGHT" (an mp4 of the whole film at that height)
# or "row FIRST STEP COLSxROWS SCALE" (a sheet of frames: FIRST, FIRST+STEP, ... at SCALE of the crop).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/../buildpc/ue-common.sh"
label="${1:?label}"; out="${2:-$UE_REPO/art/out/game/$label-clips}"
mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
cuts=(
  "bar bar 1300:330:1070:1110 clip 300"
  "bar bar_hover 330:150:1160:1285 row 11 2 6x2 1.0"
  "bar bar_loops 250:110:1235:1320 row 36 3 8x2 1.0"
  "bar bar_tray 400:250:1610:1190 row 99 1 6x2 0.8"
  "bar bar_swap 520:250:1500:1190 row 184 1 6x2 0.62"
  "bar bar_lock 110:90:1546:1335 row 297 1 14x2 1.3"
  "goods goods 1900:860:0:0 clip 400"
  "goods goods_flight 1900:860:0:0 row 96 6 4x3 0.26"
  "goods goods_chip 480:120:0:0 row 100 2 4x4 0.9"
  "pay pay 1900:860:0:0 row 12 5 4x3 0.26"
  "cheer deed 520:240:0:1190 row 8 3 4x3 0.9"
  "node node 2300:560:0:880 clip 360"
  "node node_medallion 400:420:0:1020 row 8 6 5x3 0.8"
  "node node_wake 420:240:1240:1200 row 96 2 5x4 0.8"
  "age age 1500:900:970:120 clip 420"
  "age age_row 1500:900:970:120 row 6 12 4x3 0.28"
  "live live 620:330:2800:1040 clip 300"
  "live live_row 620:330:2800:1040 row 0 20 5x3 0.62"
  "liveworks live_works 620:330:2800:1040 row 60 60 2x1 0.9"
  "title recipe 1500:820:0:0 row 12 12 4x1 0.33"
  "menu menu 1100:900:0:200 row 0 36 4x1 0.45"
)
pre="\$film = '$remote/film' -replace '/', '\\'; \$o = '$remote/clips' -replace '/', '\\'; New-Item -ItemType Directory -Force \$o | Out-Null
"
for c in "${cuts[@]}"; do
  read -r clip name crop kind a b grid scale <<< "$c"
  if [[ $kind == clip ]]; then
    ue_ps "$pre ffmpeg -hide_banner -loglevel error -y -framerate 60 -i \"\$film\\${clip}_%04d.jpg\" -vf \"crop=$crop,scale=-2:$a\" -c:v libx264 -crf 28 -preset slow -pix_fmt yuv420p -movflags +faststart \"\$o\\n3_alive_$name.mp4\"; 'clip $name'"
  else
    ue_ps "$pre ffmpeg -hide_banner -loglevel error -y -start_number $a -i \"\$film\\${clip}_%04d.jpg\" -vf \"crop=$crop,select='not(mod(n\\,$b))',scale=iw*$scale:-2,tile=$grid:padding=4:color=white\" -frames:v 1 -q:v 4 \"\$o\\n3_alive_$name.jpg\"; 'row $name'"
  fi
done
scp -q "buildpc:$remote/clips/n3_alive_*" "$out/" 2>/dev/null || true
ls -la "$out" | grep n3_alive_ | awk '{print $5, $9}'
