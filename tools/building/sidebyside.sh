#!/usr/bin/env bash
# The before and after films side by side on the build PC (v0.4 left, the pass right), labelled; stays on the build PC.
#   tools/building/sidebyside.sh <before label> <after label> <out name>
set -euo pipefail
b="${1:?before}"; a="${2:?after}"; out="${3:?name}"
d='C:/ttd/captures-build'
ssh buildpc "cd /d C:\\ttd\\captures-build && ffmpeg -y -loglevel error -ss ${OFFSET:-0} -i $b\\capture.mp4 -i $a\\capture.mp4 -filter_complex \"[0:v]scale=1720:720,drawtext=fontfile='C\\:/Windows/Fonts/arial.ttf':text='v0.4':x=24:y=24:fontsize=34:fontcolor=white:box=1:boxcolor=black@0.55:boxborderw=10[l];[1:v]scale=1720:720,drawtext=fontfile='C\\:/Windows/Fonts/arial.ttf':text='Quality pass':x=24:y=24:fontsize=34:fontcolor=white:box=1:boxcolor=black@0.55:boxborderw=10[r];[l][r]hstack=inputs=2:shortest=1\" -c:v libx264 -crf 20 -preset medium -pix_fmt yuv420p $out.mp4 && dir $out.mp4" 2>&1 | grep -v "post-quantum\|vulnerable\|upgraded\|^\*\*"
echo "the build PC: $d/$out.mp4"
