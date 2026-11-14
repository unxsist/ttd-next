#!/usr/bin/env bash
# Records path signals proved in the game (tools/rail/scripts/signals.txt and signals_rail.txt) with the camera of
# game/Content/Data/shots/signals.txt, on Marlvale. The film stays on the build PC (<UE_CAPTURE_DIR>/signals/capture.mp4);
# pull frames with tools/rail/frames.sh signals <seconds...>. Extra arguments go to tools/rail/run.sh (--res 1920x1080).
set -euo pipefail
source "$(dirname "$0")/../buildpc/ue-common.sh"
cd "$UE_REPO"
ue_ps "New-Item -ItemType Directory -Force '$UE_CAPTURE_DIR/scripts' | Out-Null; exit 0" >/dev/null
scp -q tools/rail/scripts/signals.txt "buildpc:$UE_CAPTURE_DIR/scripts/signals.txt"
scp -q tools/rail/scripts/signals_rail.txt "buildpc:$UE_CAPTURE_DIR/scripts/signals_rail.txt"
secs=$(awk '{for(i=1;i<=NF;i++) if ($i ~ /^dur=/) {sub("dur=","",$i); s+=$i}} END {printf "%d", s}' game/Content/Data/shots/signals.txt)
tools/rail/run.sh signals capture "$secs" --shots game/Content/Data/shots/signals.txt -map=marlvale \
  "-wbuiscript=$UE_CAPTURE_DIR/scripts/signals.txt" "-railscript=$UE_CAPTURE_DIR/scripts/signals_rail.txt" "$@"
