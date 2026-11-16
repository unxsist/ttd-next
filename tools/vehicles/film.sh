#!/usr/bin/env bash
# The showcase film for the player (night 4): every shot recorded in-engine on the build PC from its own game, then cut there with ffmpeg.
#
#   tools/vehicles/film.sh <take> [--shots file] [--only "a b"] [--res WxH] [--packaged] [--cut-only] [--probe]
#
#     --shots f     the shot list (default tools/vehicles/film_shots.txt)
#     --only "a b"  record only these shots (the others are kept from this take)
#     --res         recording size (default 3440x1440); the cut also writes a 1920x1080 copy
#     --packaged    record from the staged build in UE_GAME_DIR (v0.6) instead of the editor binary
#     --cut-only    do not record, only cut what this take has
#     --probe       quick look: 1280x536, every shot 4 s, a contact frame per shot pulled here (no cut)
#
# The shot list, one shot a line ("#" comments):
#   <name> | <seconds> | <game arguments> | <director shot keys> | <title, optional>
#   e.g.  express | 10 | -load=C:\ttd\showcase\1905.wbsave -wbnoui | follow=1 dist=70 bearing=300 pitch=18 fov=30 | 1905
# The shots of one game record in one run, back to back (a ticket a game, not a shot), at a fixed time step, without the
# interface. On the build PC: C:\ttd\captures\film-<take>-g<N>\capture.mp4 per game, and C:\ttd\film\<take>\ with the cut:
#   waybill_showcase_3440.mp4, waybill_showcase_1920.mp4 (music under it if C:\ttd\film\music.mp3 or .wav exists).
set -uo pipefail
cd "$(dirname "$0")/../.."
export UE_SLOT_SHARE=${UE_SLOT_SHARE:-1} UE_BEAST_DIR=${UE_BEAST_DIR:-C:/dev/ttd-next-sound} UE_BUNDLE=${UE_BUNDLE:-ttd-next-sound.bundle} UE_SLOT_LABEL=vehicles-engine TMPDIR=${TMPDIR:-$PWD/build/tmp}
take="${1:?take}"; shift
list=tools/vehicles/film_shots.txt; only=""; res=3440x1440; packaged=""; cutonly=0; probe=0
while [[ $# -gt 0 ]]; do
  case "$1" in
    --shots) list="$2"; shift ;;
    --only) only=" $2 "; shift ;;
    --res) res="$2"; shift ;;
    --packaged) packaged="--packaged" ;;
    --cut-only) cutonly=1 ;;
    --probe) probe=1; res=1280x536 ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac; shift
done
work="build/tmp/film/$take"; mkdir -p "$work" "game/Saved/cycles/film-$take"
# art manifest: main's (this checkout's own is not in git)
tools/buildpc/brun.sh 'Copy-Item C:\dev\ttd-next\game\Content\Data\assets.json C:\dev\ttd-next-sound\game\Content\Data\assets.json.new -Force; Move-Item C:\dev\ttd-next-sound\game\Content\Data\assets.json.new C:\dev\ttd-next-sound\game\Content\Data\assets.json -Force' >/dev/null 2>&1
# Group the shots by game (their arguments): one recording a game, its shots back to back with a second of run-up each
# (the camera has cut and the view streams in), cut off again in the cut.
names=(); durs=(); titles=(); groups=(); offs=()
declare -A gidx=(); gargs=(); gfile=(); glen=()
while IFS='|' read -r name secs args keys title; do
  trim() { local v="$*"; v="${v#"${v%%[![:space:]]*}"}"; printf '%s' "${v%"${v##*[![:space:]]}"}"; }
  name=$(trim "$name"); [[ -z "$name" || "$name" == \#* ]] && continue
  secs=$(trim "$secs"); args=$(trim "$args"); keys=$(trim "$keys"); title=$(trim "${title:-}")
  [[ $probe == 1 ]] && secs=4
  if [[ -z "${gidx[$args]+x}" ]]; then gidx[$args]=${#gargs[@]}; gargs+=("$args"); gfile+=("$work/g${#gargs[@]}.txt"); glen+=(0); : > "$work/g${#gargs[@]}.txt"; fi
  g=${gidx[$args]}
  st=$(sed -n 's/.*\bstart=\([0-9]*\).*/\1/p' <<< "$keys")   # a scripted shot: where in its recording the cut starts
  names+=("$name"); durs+=("$secs"); titles+=("$title"); groups+=("$g"); offs+=("${st:-$(( ${glen[$g]} + 1 ))}")
  [[ -n "$st" ]] && glen[$g]=$(( st + secs - 1 ))
  cut=""; [[ ${glen[$g]} -gt 0 ]] && cut=" cut=1"
  printf 'shot %s dur=%s %s%s\n' "$name" "$((secs + 1))" "$keys" "$cut" >> "${gfile[$g]}"
  glen[$g]=$(( ${glen[$g]} + secs + 1 ))
done < "$list"
if [[ $cutonly == 0 ]]; then
  for g in "${!gargs[@]}"; do
    label="film-$take-g$g"
    if [[ -n "$only" ]]; then hit=0; for i in "${!names[@]}"; do [[ ${groups[$i]} == "$g" && "$only" == *" ${names[$i]} "* ]] && hit=1; done; [[ $hit == 0 ]] && continue; fi
    echo "== game $g (${glen[$g]} s): ${gargs[$g]}"
    a="${gargs[$g]}"; noui="-wbnoui"; [[ "$a" == *"+ui"* ]] && { noui=""; a="${a//+ui/}"; }   # "+ui" in a game's arguments: the interface shows
    # "@space" in a game's arguments: recorded in space's checkout (its launch field is only on its branch); its env only
    envs=(); if [[ "$a" == *"@space"* ]]; then a="${a//@space/}"; envs=(env UE_BEAST_DIR=C:/dev/ttd-next-space UE_BUNDLE=ttd-next-space.bundle UE_CAPTURE_DIR=C:/ttd/captures-space); fi
    if [[ "$a" == *"-wbuiscript="* ]]; then
      # an interface script drives the camera itself (build-lead's showcase_build.txt): no director, a bogus shot list
      "${envs[@]}" tools/rail/run.sh "$label" capture "$(( ${glen[$g]} + 1 ))" $packaged --res "$res" $noui -shots=C:/ttd/film/none.txt $a | tail -2
    else
      "${envs[@]}" tools/rail/run.sh "$label" capture "$(( ${glen[$g]} + 1 ))" $packaged --shots "${gfile[$g]}" --res "$res" $noui $a | tail -2
    fi
    if [[ $probe == 1 ]]; then
      ts=(); for i in "${!names[@]}"; do [[ ${groups[$i]} == "$g" ]] && ts+=("$(( ${offs[$i]} + 2 ))"); done
      tools/rail/frames.sh "$label" --width 1280 "${ts[@]:0:6}" >/dev/null 2>&1; [[ ${#ts[@]} -gt 6 ]] && tools/rail/frames.sh "$label" --width 1280 "${ts[@]:6:6}" >/dev/null 2>&1
      for i in "${!names[@]}"; do [[ ${groups[$i]} == "$g" ]] && cp "game/Saved/cycles/$label/frame_$(( ${offs[$i]} + 2 )).jpg" "game/Saved/cycles/film-$take/${names[$i]}.jpg" 2>/dev/null; done
    fi
  done
fi
[[ $probe == 1 ]] && { echo "PROBE DONE $take: game/Saved/cycles/film-$take/"; exit 0; }

# ---- the cut, on the build PC: each shot trimmed (the run-up off), faded, titled; joined; music; a 1920 copy
ps="\$ErrorActionPreference = 'Continue'; \$d = 'C:/ttd/film/$take'; New-Item -ItemType Directory -Force \$d | Out-Null; Remove-Item \"\$d/part_*.mp4\" -ErrorAction SilentlyContinue; \$list = @();"
ps+=" \$font = 'C\\:/dev/ttd-next-sound/game/Content/Ui/Fonts/Barlow-SemiBold.ttf';"
for i in "${!names[@]}"; do
  n=${names[$i]}; s=${durs[$i]}; t=${titles[$i]}; out=$(printf '%02d' "$i"); g=${groups[$i]}; o=${offs[$i]}
  cap="C:/ttd/captures"; [[ "${gargs[$g]}" == *"@space"* ]] && cap="C:/ttd/captures-space"
  fo=$(awk -v s="$s" 'BEGIN { printf "%.2f", s - 0.6 }')
  vf="trim=start=$o:duration=$s,setpts=PTS-STARTPTS,fade=t=in:st=0:d=0.6,fade=t=out:st=$fo:d=0.6"
  if [[ -n "$t" ]]; then
    te=$(awk -v s="$s" 'BEGIN { printf "%.2f", (s < 6 ? s - 1 : 4.5) }')
    vf+=",drawtext=fontfile='\$font':text='$t':fontsize=h*0.045:fontcolor=white@0.92:x=w*0.06:y=h*0.84:shadowcolor=black@0.35:shadowx=2:shadowy=2:alpha='if(lt(t,0.8),0,if(lt(t,1.6),(t-0.8)/0.8,if(lt(t,$te),1,max(0,1-(t-$te)/0.6))))'"
  fi
  ps+=" & ffmpeg -y -loglevel error -i '$cap/film-$take-g$g/capture.mp4' -vf \"$vf\" -an -c:v libx264 -preset slow -crf 15 -pix_fmt yuv420p -r 60 \"\$d/part_$out.mp4\"; if (Test-Path \"\$d/part_$out.mp4\") { \$list += \"file '\$d/part_$out.mp4'\" } else { 'missing: $n' };"
done
ps+=" \$list | Set-Content -Encoding ascii \"\$d/parts.txt\"; & ffmpeg -y -loglevel error -f concat -safe 0 -i \"\$d/parts.txt\" -c copy \"\$d/silent.mp4\";"
ps+=" \$m = @('C:/ttd/film/music.wav','C:/ttd/film/music.mp3') | Where-Object { Test-Path \$_ } | Select-Object -First 1;"
ps+=" \$len = [double](& ffprobe -v error -show_entries format=duration -of csv=p=0 \"\$d/silent.mp4\");"
ps+=" if (\$m) { & ffmpeg -y -loglevel error -i \"\$d/silent.mp4\" -i \$m -filter_complex \"[1:a]atrim=0:\$len,afade=t=in:d=1.5,afade=t=out:st=\$([math]::Max(0,\$len-3)):d=3[a]\" -map 0:v -map '[a]' -c:v copy -c:a aac -b:a 256k -shortest \"\$d/waybill_showcase_3440.mp4\" } else { Copy-Item \"\$d/silent.mp4\" \"\$d/waybill_showcase_3440.mp4\" -Force };"
ps+=" & ffmpeg -y -loglevel error -i \"\$d/waybill_showcase_3440.mp4\" -vf 'scale=1920:-2:flags=lanczos,pad=1920:1080:(ow-iw)/2:(oh-ih)/2' -c:v libx264 -preset slow -crf 17 -c:a copy \"\$d/waybill_showcase_1920.mp4\";"
ps+=" Get-ChildItem \$d/waybill_showcase_*.mp4 | ForEach-Object { \$_.Name + ' ' + [int](\$_.Length/1MB) + ' MB' }; 'length ' + \$len + ' s'"
printf '%s\n' "$ps" > "$work/cut.ps1"
ssh -o ConnectTimeout=10 buildpc "if not exist C:\\ttd\\film\\$take mkdir C:\\ttd\\film\\$take" >/dev/null 2>&1
scp -q "$work/cut.ps1" "buildpc:C:/ttd/film/$take/cut.ps1"
tools/buildpc/brun.sh "& 'C:/ttd/film/$take/cut.ps1'"
echo "FILM CUT $take: C:\\ttd\\film\\$take\\waybill_showcase_3440.mp4 (and _1920)"
