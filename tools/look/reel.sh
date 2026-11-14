#!/usr/bin/env bash
# The film of two years (Marlvale 1905 to 2050), re-shot with one command.
#
#   tools/look/reel.sh [take] [--rough] [--only "seg seg"] [--fresh] [--no-build] [--reel <file>] [--tune <file>]
#
# The reel is game/Content/Data/shots/beyond.txt (format: tools/look/reel.py). Every clip (a segment
# in one year) is recorded in a run of its own, so a bad minute on the shared machine costs one clip;
# a clip already recorded with the same shot, settings and tune is kept. 1905 clips run on
# -map=marlvale with the film's railway laid at start (-wbfilmrail), 2050 clips on -map=marlvale_2050.
# Then the clips are joined on the build PC (dissolves between the years, cuts or dissolves between
# segments, a fade in and out):
#
#   C:\ttd\captures-look\<take>\reel.mp4                    the film, silent
#
# and eight frames of every clip come back to game/Saved/cycles/<take>/shots/.
# Run long scripts from a copy (bash reads a script as it runs): cp tools/look/reel.sh /tmp/x.sh && bash /tmp/x.sh ...
set -euo pipefail
cd "$(dirname "$0")/../.."
[[ -f tools/look/env.sh ]] || cd ..
source tools/look/env.sh
source tools/buildpc/ue-common.sh
take=beyond; res=2560x1440; fps=60; only=""; fresh=0; build=1; reel=game/Content/Data/shots/beyond.txt; tune=game/Tune/film_beyond.txt
[[ $# -gt 0 && "$1" != --* ]] && { take="$1"; shift; }
while [[ $# -gt 0 ]]; do
  case "$1" in
    --rough) res=1280x720; fps=30 ;;
    --only) only=" $2 "; shift ;;
    --fresh) fresh=1 ;;
    --no-build) build=0 ;;
    --reel) reel="$2"; shift ;;
    --tune) tune="$2"; shift ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac; shift
done
work="game/Saved/reel/$take"; mkdir -p "$work" "game/Saved/cycles/$take/shots"
rm -f "$work"/[0-9][0-9]_*.txt
python3 tools/look/reel.py split "$reel" "$work" > /dev/null
if [[ $build == 1 ]]; then tools/buildpc/ue-build.sh; else tools/buildpc/ue-sync.sh; fi
t0=$(date +%s)
remote_take="$UE_CAPTURE_DIR/$take"
ue_ps "New-Item -ItemType Directory -Force '$remote_take/shots' | Out-Null; exit 0" >/dev/null
failed=""
# The list is read on its own descriptor: ssh and the game runs inside the loop would swallow stdin.
while read -r id year dur <&3; do
  [[ -z "$id" ]] && continue
  seg="${id#*_}"; seg="${seg%_*}"
  label="$take-$id"; remote="$UE_CAPTURE_DIR/$label"; f="$work/$id.txt"
  if [[ $year == 1905 ]]; then args=(-map=marlvale -wbfilmrail); else args=(-map=marlvale_2050); fi
  have=$(ue_ps "if (Test-Path '$remote/done.txt') { Get-Content '$remote/done.txt' } else { 'no' }" | tr -d '\r' | tail -1)
  want="$res@$fps $(cat "$f" "$tune" | md5sum | cut -c1-12)"
  if [[ $fresh == 0 && "$have" == "$want" && ( -z "$only" || "$only" != *" $seg "* ) ]]; then echo "clip $id: kept"; continue; fi
  if [[ -n "$only" && "$only" != *" $seg "* && "$have" != no ]]; then echo "clip $id: kept (not asked for)"; continue; fi
  # A teammate can hold the machine between clips (an import into main's content cannot save files a game
  # holds open): while C:\ttd\tmp\look-hold.txt exists no new clip starts (at most 20 minutes).
  for wait in $(seq 1 60); do
    [[ "$(ue_ps "Test-Path 'C:/ttd/tmp/look-hold.txt'" | tr -d '\r' | tail -1)" == True ]] || break
    echo "   held by C:/ttd/tmp/look-hold.txt ($(date +%H:%M))"; sleep 20
  done
  # Never beside a starved machine: a capture next to three other games crawls, and paging makes it worse.
  for wait in $(seq 1 40); do
    free=$(ue_ps "[int]((Get-CimInstance Win32_OperatingSystem).FreeVirtualMemory / 1MB)" | tr -d '\r' | tail -1)
    [[ "${free:-0}" -ge "${REEL_MIN_FREE_GB:-6}" ]] && break
    echo "   waiting: ${free} GB of commit free, ${REEL_MIN_FREE_GB:-6} wanted"; sleep 30
  done
  echo "clip $id: recording $dur s at $res, $fps fps ($year)"
  ue_ps "Remove-Item '$remote/done.txt' -ErrorAction SilentlyContinue; exit 0" >/dev/null
  tools/look/run-nobuild.sh "$label" capture "$dur" --no-sync --res "$res" --fps "$fps" --shots "$f" --tune "$tune" "${args[@]}" -wbnoui > "$work/$id.log" 2>&1 || true
  frames=$(grep -o '"frames": [0-9]*' "game/Saved/cycles/$label/report.json" 2>/dev/null | grep -o '[0-9]*$' || echo 0)
  speed=$(grep -o '"capture_speed_fps": [0-9.]*' "game/Saved/cycles/$label/report.json" 2>/dev/null | grep -o '[0-9.]*$' || echo 0)
  wanted=$(awk -v d="$dur" -v f="$fps" 'BEGIN { printf "%d", d * f + 0.5 }')
  if [[ "$frames" == "$wanted" ]]; then
    ue_ps "Set-Content -Path '$remote/done.txt' -Value '$want'; exit 0" >/dev/null
    printf '   %s frames at %.1f frames a second\n' "$frames" "$speed"
  else
    echo "   FAILED: $frames of $wanted frames (see $work/$id.log)"; failed+=" $id"
  fi
  step=$(awk -v d="$dur" 'BEGIN { printf "%.4f", d / 8 }')
  ue_ps "& ffmpeg -y -loglevel error -i '$remote/capture.mp4' -vf \"fps=1/$step,scale=640:360:flags=lanczos,tile=4x2\" -frames:v 1 -q:v 4 '$remote_take/shots/$id.jpg'; exit 0" >/dev/null
  scp -q "buildpc:$remote_take/shots/$id.jpg" "game/Saved/cycles/$take/shots/" 2>/dev/null || true
done 3< "$work/clips.txt"
[[ -n "$failed" ]] && { echo "not joined: these clips failed:$failed. Run again (finished clips are kept)."; exit 1; }
python3 tools/look/reel.py assemble "$reel" "$take" "$UE_CAPTURE_DIR" "$work/assemble.ps1" --fps "$fps" --res "$res"
scp -q "$work/reel_filter.txt" "buildpc:$remote_take/reel_filter.txt"
scp -q "$work/assemble.ps1" "buildpc:C:/ttd/tmp/look-reel-$take.ps1"
ssh -o ConnectTimeout=10 buildpc "powershell -NoProfile -ExecutionPolicy Bypass -File C:/ttd/tmp/look-reel-$take.ps1" 2>&1 | ue_filter
echo "take '$take': $(( ($(date +%s) - t0) / 60 )) min. Film: the build PC $remote_take/reel.mp4; frames of every clip: game/Saved/cycles/$take/shots/"
