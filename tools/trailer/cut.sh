#!/usr/bin/env bash
# tr-footage: cuts a film of a run (C:\ttd\captures\<label>\film\<film>_0000.jpg ..., 60 a second, every still one step)
# into a trailer clip on the build PC, C:\ttd\trailer\clips\<ID>.mp4 (H.264, crf 12, yuv420p, 60 fps, full size), and pulls back
# a sheet of frames (one every half second) to art/out/trailer/<ID>_sheet.jpg. A clip already on the board is never
# overwritten (give a new ID: <ID>_b).
#   tools/trailer/cut.sh <label> <film> <ID> [first-frame] [frames]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/../buildpc/ue-common.sh"
label="${1:?label}"; film="${2:?film}"; id="${3:?ID}"; first="${4:-0}"; n="${5:-100000}"
out="$UE_REPO/art/out/trailer"; mkdir -p "$out"
"$here/../buildpc/brun.sh" "
  \$f = 'C:\\ttd\\captures\\$label\\film'; \$c = 'C:\\ttd\\trailer\\clips'; New-Item -ItemType Directory -Force \$c | Out-Null
  if (Test-Path \"\$c\\$id.mp4\") { 'EXISTS: $id.mp4 is on the board already'; exit 3 }
  \$count = (Get-ChildItem \"\$f\\${film}_*.jpg\").Count; 'stills: ' + \$count
  ffmpeg -hide_banner -loglevel error -y -framerate 60 -start_number $first -i \"\$f\\${film}_%04d.jpg\" -frames:v $n -c:v libx264 -crf 12 -preset slow -pix_fmt yuv420p -colorspace bt709 -color_primaries bt709 -color_trc bt709 -movflags +faststart \"\$c\\$id.mp4\"
  ffmpeg -hide_banner -loglevel error -y -i \"\$c\\$id.mp4\" -vf \"select='not(mod(n\\,30))',scale=640:-2,tile=4x8:padding=4:color=white\" -frames:v 1 -q:v 4 \"C:\\ttd\\trailer\\sheets\\${id}_sheet.jpg\" 2>&1 | Out-Null
  ffprobe -v error -select_streams v:0 -show_entries stream=width,height,r_frame_rate,nb_frames -of csv=p=0 \"\$c\\$id.mp4\"
  (Get-Item \"\$c\\$id.mp4\").Length / 1MB
" 2>&1 | tail -5
scp -q "buildpc:C:/ttd/trailer/sheets/${id}_sheet.jpg" "$out/" 2>/dev/null && echo "sheet: $out/${id}_sheet.jpg"
