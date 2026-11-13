#!/usr/bin/env bash
# Pulls single frames (and optionally a contact sheet) out of a capture that stays on the build PC.
#   tools/rail/frames.sh <label> [--sheet COLSxROWS] [--width W] <seconds> [<seconds> ...]
# Frames land in game/Saved/cycles/<label>/frame_<seconds>.jpg (not in git). Uses the same
# environment as tools/buildpc/ue-*.sh (UE_CAPTURE_DIR).
set -euo pipefail
source "$(dirname "$0")/../buildpc/ue-common.sh"
label="${1:?label}"; shift
sheet=""; width=2560
while [[ "${1:-}" == --* ]]; do
  case "$1" in --sheet) sheet="$2"; shift ;; --width) width="$2"; shift ;; *) echo "unknown option $1"; exit 2 ;; esac; shift
done
out="$UE_REPO/game/Saved/cycles/$label"; mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
# Six frames to a command: a longer one does not fit PowerShell's encoded command line, and fails without a word.
cmds=""; n=0
for t in "$@"; do
  cmds+="& ffmpeg -y -loglevel error -ss $t -i '$remote/capture.mp4' -frames:v 1 -vf scale=$width:-2:flags=lanczos -q:v 3 '$remote/frame_$t.jpg'; "
  n=$((n + 1))
  if (( n % 6 == 0 )); then ue_ps "$cmds exit 0" >/dev/null; cmds=""; fi
done
if [[ -n "$sheet" ]]; then
  cols="${sheet%x*}"; rows="${sheet#*x}"; n=$((cols * rows))
  cmds+="\$f = [int](& ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=nb_read_packets -of csv=p=0 '$remote/capture.mp4'); \$s = [Math]::Max(1, [int][Math]::Floor(\$f / $n)); & ffmpeg -y -loglevel error -i '$remote/capture.mp4' -vf \"select='not(mod(n\\,\$s))',scale=960:540:flags=lanczos,tile=${cols}x${rows}\" -frames:v 1 -q:v 4 '$remote/sheet_big.jpg'; "
fi
ue_ps "$cmds exit 0" >/dev/null
for t in "$@"; do scp -q "buildpc:$remote/frame_$t.jpg" "$out/" 2>/dev/null || echo "no frame at $t"; done
[[ -n "$sheet" ]] && scp -q "buildpc:$remote/sheet_big.jpg" "$out/" 2>/dev/null
ls -la "$out" | grep -E "frame_|sheet_big" || true
