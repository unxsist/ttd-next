#!/usr/bin/env bash
# step 2b ui-age: a film of the interface (the script command `filmui NAME SECONDS FPS`) as one sheet of its frames,
# made on the build PC with ffmpeg and pulled back as a small JPG (the frames themselves stay there).
#   tools/ui/n3_age_film_sheet.sh <run label> <film name> <crop W:H:X:Y> <every Nth frame> <columns>x<rows> <out.jpg>
set -euo pipefail
label="${1:?run label}"; name="${2:?film name}"; crop="${3:?crop}"; nth="${4:-2}"; tile="${5:-8x3}"; out="${6:?out.jpg}"
here="$(cd "$(dirname "$0")" && pwd)"
dir="C:/ttd/captures/$label/film"
"$here/../buildpc/brun.sh" "ffmpeg -hide_banner -loglevel error -y -framerate 30 -i '$dir/${name}_%04d.jpg' -vf \"select='not(mod(n\,$nth))',crop=$crop,scale=iw/2:-1,tile=$tile\" -frames:v 1 -q:v 4 '$dir/${name}_sheet.jpg'; if (Test-Path '$dir/${name}_sheet.jpg') { 'sheet made' } else { 'NO SHEET' }"
scp -q "buildpc:$dir/${name}_sheet.jpg" "$out"
ls -la "$out" | awk '{print $5, $9}'
