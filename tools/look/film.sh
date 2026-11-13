#!/usr/bin/env bash
# The showcase film, re-shot with one command.
#
#   tools/look/film.sh [take label] [options]
#
#     --rough            1280x720 at 30 fps (a few minutes) instead of 2560x1440 at 60 fps
#     --only "a b"       re-shoot only the shots named (the others are kept from this take)
#     --fresh            re-shoot every shot even if this take already has it
#     --no-build         do not compile first (nothing but shot lists and tune files changed)
#     --no-sound         leave the film silent
#     --tune <file>      look overrides for this take (default: game/Tune/film.txt)
#
# The film is game/Content/Data/shots/film.txt. Each shot is recorded in a run of its own, because
# the build PC is shared: a single two-minute recording at full size is lost if the machine is busy for
# a minute (the runner ends a recording that falls too far behind), and one shot caught at a bad
# moment (a material being rebuilt under it) would cost the whole take. A shot names its own
# moment in the express's lap, so the pieces join as if recorded in one go. Then, on the build PC:
#
#   C:\ttd\captures-look\<take>\capture.mp4                 the shots joined, as recorded
#   C:\ttd\captures-look\<take>\waybill_showcase.mp4        trimmed, faded in and out, silent
#   C:\ttd\captures-look\<take>\waybill_showcase_sound.mp4  with the soundtrack (tools/look/sound.py)
#
# and here, to judge the take: game/Saved/cycles/<take>/shots/NN_<shot>.jpg (eight frames of each shot).
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
source tools/buildpc/ue-common.sh
take=film; res=2560x1440; fps=60; only=""; fresh=0; build=1; sound=1; tune=(--tune game/Tune/film.txt)
[[ $# -gt 0 && "$1" != --* ]] && { take="$1"; shift; }
while [[ $# -gt 0 ]]; do
  case "$1" in
    --rough) res=1280x720; fps=30 ;;
    --only) only=" $2 "; shift ;;
    --fresh) fresh=1 ;;
    --no-build) build=0 ;;
    --no-sound) sound=0 ;;
    --tune) tune=(--tune "$2"); shift ;;
    *) echo "unknown option $1"; exit 2 ;;
  esac; shift
done
list=game/Content/Data/shots/film.txt
work="game/Saved/film/$take"; mkdir -p "$work" "game/Saved/cycles/$take/shots"
if [[ $build == 1 ]]; then tools/buildpc/ue-build.sh; else tools/buildpc/ue-sync.sh; fi
t0=$(date +%s)

# One shot list per shot: its line and the events that belong to it.
awk -v dir="$work" '
  /^[ \t]*shot[ \t]/ { n++; file = sprintf("%s/%02d_%s.txt", dir, n, $2); print $0 > file; next }
  /^[ \t]*at[ \t]/ && n > 0 { print $0 >> file }' "$list"

remote_take="$UE_CAPTURE_DIR/$take"
ue_ps "New-Item -ItemType Directory -Force '$remote_take/shots' | Out-Null; exit 0" >/dev/null
n=0; concat=""; failed=""
for f in "$work"/[0-9][0-9]_*.txt; do
  n=$((n + 1)); id=$(basename "$f" .txt); name="${id#*_}"
  dur=$(awk '$1 == "shot" { d = 5; for (i = 3; i <= NF; i++) if ($i ~ /^dur=/) d = substr($i, 5); print d }' "$f")
  label="$take-$id"; remote="$UE_CAPTURE_DIR/$label"
  concat+="file '$remote/capture.mp4'\n"
  have=$(ue_ps "if (Test-Path '$remote/done.txt') { Get-Content '$remote/done.txt' } else { 'no' }" | tr -d '\r' | tail -1)
  want="$res@$fps $(cat "$f" "${tune[1]}" | md5sum | cut -c1-12)"
  if [[ $fresh == 0 && "$have" == "$want" && ( -z "$only" || "$only" != *" $name "* ) ]]; then
    echo "shot $id: kept"
    continue
  fi
  if [[ -n "$only" && "$only" != *" $name "* && "$have" != no ]]; then
    echo "shot $id: kept (not asked for; it was recorded with other settings: $have)"
    continue
  fi
  echo "shot $id: recording $dur s at $res, $fps fps"
  ue_ps "Remove-Item '$remote/done.txt' -ErrorAction SilentlyContinue; exit 0" >/dev/null
  tools/look/run-nobuild.sh "$label" capture "$dur" --no-sync --res "$res" --fps "$fps" --shots "$f" "${tune[@]}" -wbnoui > "$work/$id.log" 2>&1 || true
  frames=$(grep -o '"frames": [0-9]*' "game/Saved/cycles/$label/report.json" 2>/dev/null | grep -o '[0-9]*$' || echo 0)
  speed=$(grep -o '"capture_speed_fps": [0-9.]*' "game/Saved/cycles/$label/report.json" 2>/dev/null | grep -o '[0-9.]*$' || echo 0)
  wanted=$(awk -v d="$dur" -v f="$fps" 'BEGIN { printf "%d", d * f + 0.5 }')
  if [[ "$frames" == "$wanted" ]]; then
    ue_ps "Set-Content -Path '$remote/done.txt' -Value '$want'; exit 0" >/dev/null
    printf '   %s frames at %.1f frames a second\n' "$frames" "$speed"
  else
    echo "   FAILED: $frames of $wanted frames (see $work/$id.log)"; failed+=" $name"
  fi
  # Eight frames of the shot, for judging it.
  step=$(awk -v d="$dur" 'BEGIN { printf "%.4f", d / 8 }')
  ue_ps "& ffmpeg -y -loglevel error -i '$remote/capture.mp4' -vf \"fps=1/$step,scale=640:360:flags=lanczos,tile=4x2\" -frames:v 1 -q:v 4 '$remote_take/shots/$id.jpg'; exit 0" >/dev/null
  scp -q "buildpc:$remote_take/shots/$id.jpg" "game/Saved/cycles/$take/shots/" 2>/dev/null || true
done
[[ -n "$failed" ]] && { echo "not joined: these shots failed:$failed. Run again (finished shots are kept)."; exit 1; }

# Join. Every shot came from the same encoder with the same settings, so nothing is re-encoded here.
printf "$concat" > "$work/concat.txt"
scp -q "$work/concat.txt" "buildpc:$remote_take/concat.txt"
ue_ps "& ffmpeg -y -loglevel error -f concat -safe 0 -i '$remote_take/concat.txt' -c copy -movflags +faststart '$remote_take/capture.mp4'; '{0} MB' -f [int]((Get-Item '$remote_take/capture.mp4').Length / 1MB)" | tail -1
if [[ $sound == 1 ]]; then python3 tools/look/sound.py "$take"; else python3 tools/look/sound.py "$take" --silent-only 2>/dev/null || true; fi
echo "take '$take': $n shots in $(( ($(date +%s) - t0) / 60 )) min. Frames of every shot: game/Saved/cycles/$take/shots/"
