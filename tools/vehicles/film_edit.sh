#!/usr/bin/env bash
# Re-cut a film from captures that already exist on the build PC, by an edit list (no game runs).
#
#   tools/vehicles/film_edit.sh <cut name> <edit list>
#   e.g. tools/vehicles/film_edit.sh v2 tools/vehicles/film_v2_edit.txt
#
# The edit list, one part a line: <capture folder on the build PC> <start second> <duration> [title]
#   e.g.  C:/ttd/captures/film-f1-g0 12 5
#         C:/ttd/captures/film-f1-g0 6 4 1860
# Each part is trimmed from <folder>/capture.mp4, faded 0.6 s in and out, titled (Barlow SemiBold, bottom left), joined,
# the music C:\ttd\film\music.wav laid under it, and a 1920x1080 copy made (the last steps are film.sh's own lines).
# Output on the build PC: C:\ttd\film\<cut name>\waybill_showcase_3440.mp4 and waybill_showcase_1920.mp4.
# A duration longer than the capture gives a shorter part without a fade-out: check the part lengths it prints.
# Assembled on 2026-11-16 from the commands that cut v2; the commands ran, this file as a whole was not re-run.
set -uo pipefail
cd "$(dirname "$0")/../.."
name="${1:?cut name}"; edit="${2:?edit list}"
d="C:/ttd/film/$name"; mkdir -p build/tmp
ps="\$ErrorActionPreference = 'Continue'; \$d = '$d'; New-Item -ItemType Directory -Force \$d | Out-Null; Remove-Item \"\$d/part_*.mp4\" -ErrorAction SilentlyContinue; \$list = @(); \$font = 'C\\:/dev/ttd-next-sound/game/Content/Ui/Fonts/Barlow-SemiBold.ttf';"
i=0
while read -r src o s t; do
  [[ -z "$src" || "$src" == \#* ]] && continue
  out=$(printf '%02d' $i); i=$((i+1))
  fo=$(awk -v s="$s" 'BEGIN { printf "%.2f", s - 0.6 }')
  vf="trim=start=$o:duration=$s,setpts=PTS-STARTPTS,fade=t=in:st=0:d=0.6,fade=t=out:st=$fo:d=0.6"
  if [[ -n "$t" ]]; then
    te=$(awk -v s="$s" 'BEGIN { printf "%.2f", (s < 6 ? s - 1 : 4.5) }')
    vf+=",drawtext=fontfile='\$font':text='$t':fontsize=h*0.0675:fontcolor=white@0.92:x=w*0.06:y=h*0.80:shadowcolor=black@0.35:shadowx=3:shadowy=3:alpha='if(lt(t,0.8),0,if(lt(t,1.6),(t-0.8)/0.8,if(lt(t,$te),1,max(0,1-(t-$te)/0.6))))'"
  fi
  ps+=" & ffmpeg -y -loglevel error -i '$src/capture.mp4' -vf \"$vf\" -an -c:v libx264 -preset slow -crf 15 -pix_fmt yuv420p -r 60 \"\$d/part_$out.mp4\"; if (Test-Path \"\$d/part_$out.mp4\") { \$list += \"file '\$d/part_$out.mp4'\" } else { 'missing: $out' };"
done < "$edit"
# concat, music and the 1920 copy: the same lines film.sh uses
source <(sed -n '/^ps+=" \\$list | Set-Content/,/^ps+=" Get-ChildItem/p' tools/vehicles/film.sh)
ps+="; Get-ChildItem \"\$d/part_*.mp4\" | ForEach-Object { \$_.Name + ' ' + (& ffprobe -v error -show_entries format=duration -of csv=p=0 \$_.FullName) }"
printf '%s\n' "$ps" > "build/tmp/cut_$name.ps1"
ssh -o ConnectTimeout=10 buildpc "if not exist C:\\ttd\\film\\$name mkdir C:\\ttd\\film\\$name" >/dev/null 2>&1
scp -q "build/tmp/cut_$name.ps1" "buildpc:C:/ttd/film/$name/cut.ps1"
tools/buildpc/brun.sh "& 'C:/ttd/film/$name/cut.ps1'"
echo "FILM CUT $name: C:\\ttd\\film\\$name\\waybill_showcase_3440.mp4 (and _1920)"
