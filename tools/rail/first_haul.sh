#!/usr/bin/env bash
# Records slice 1 played by pointer and keys (tools/rail/scripts/first_haul.txt) with the camera of
# game/Content/Data/shots/first_haul.txt. The film stays on the build PC (<UE_CAPTURE_DIR>/first-haul/capture.mp4);
# pull frames with tools/rail/frames.sh first-haul <seconds...>.
set -euo pipefail
source "$(dirname "$0")/../buildpc/ue-common.sh"
cd "$UE_REPO"
ue_ps "New-Item -ItemType Directory -Force '$UE_CAPTURE_DIR/scripts' | Out-Null; exit 0" >/dev/null
scp -q tools/rail/scripts/first_haul.txt "buildpc:$UE_CAPTURE_DIR/scripts/first_haul.txt"
# The film's length, for the runner's patience on a shared machine (twelve seconds of waiting for each of the film's).
secs=$(awk '{for(i=1;i<=NF;i++) if ($i ~ /^dur=/) {sub("dur=","",$i); s+=$i}} END {printf "%d", s}' game/Content/Data/shots/first_haul.txt)
tools/rail/run.sh first-haul capture "$secs" --shots game/Content/Data/shots/first_haul.txt "-wbuiscript=$UE_CAPTURE_DIR/scripts/first_haul.txt" "$@"
