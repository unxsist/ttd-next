#!/usr/bin/env bash
# One run of the game on the build PC without building first (the binaries that are there are used).
#   tools/rail/run.sh <label> capture|perf|shots <seconds> [--packaged] [--shots f] [--tune f] [--pull name|all] [--res WxH] [game args...]
# By default the uncooked project runs with the editor binary (-game). --packaged runs the staged
# build instead (tools/buildpc/ue-package.sh must have made one).
# Like tools/buildpc/ue-cycle.sh, minus the sync and the build: several jobs share the build PC's one
# build lock, and a review batch of a dozen runs should not queue for it a dozen times.
set -euo pipefail
source "$(dirname "$0")/../buildpc/ue-common.sh"
label="${1:?label}"; mode="${2:?capture|perf|shots}"; seconds="${3:?seconds}"; shift 3
editor="-Editor"; tune=""; shots=""; pulls=(); extra=""; resx=2560; resy=1440
while [[ $# -gt 0 ]]; do
  case "$1" in
    --packaged) editor="" ;;
    --tune) tune="$2"; shift ;;
    --shots) shots="$2"; shift ;;
    --pull) pulls+=("$2"); shift ;;
    --res) resx="${2%x*}"; resy="${2#*x}"; shift ;;
    *) extra="$extra $1" ;;
  esac; shift
done
extra="${extra# }"
out="$UE_REPO/game/Saved/cycles/$label"; rm -rf "$out"; mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
ue_ps "New-Item -ItemType Directory -Force '$remote' | Out-Null; Remove-Item '$remote/tune.txt','$remote/shots.txt' -ErrorAction SilentlyContinue; exit 0" >/dev/null
[[ -n "$tune" ]] && scp -q "$tune" "buildpc:$remote/tune.txt"
[[ -n "$shots" ]] && scp -q "$shots" "buildpc:$remote/shots.txt"
ue_ps "& .\\Tools\\Pc\\run.ps1 -Label '$label' -Mode $mode -Seconds $seconds -ResX $resx -ResY $resy -Fps 60 -Extra '$extra' $editor; exit 0" > "$out/run.txt"
for f in sheet.jpg report.json rail.json summary.txt stills.txt; do scp -q "buildpc:$remote/$f" "$out/$f" 2>/dev/null || true; done
for p in "${pulls[@]:-}"; do
  [[ -z "$p" ]] && continue
  if [[ "$p" == all ]]; then scp -q "buildpc:$remote/stills/*.jpg" "$out/" 2>/dev/null || true
  else scp -q "buildpc:$remote/stills/*_$p.jpg" "$out/" 2>/dev/null || true; fi
done
grep -h "run:\|capture.mp4:\|TIMEOUT" "$out/run.txt" | head -3 || true
[[ -f "$out/summary.txt" ]] && grep -h "rail: running\|rail: track built\|chimneys\|Error\|Fatal" "$out/summary.txt" | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | cut -c1-230 | head -6 || true
[[ -f "$out/report.json" ]] && tr -d '\n\t' < "$out/report.json" | cut -c1-420 && echo
[[ -f "$out/rail.json" ]] && tr -d '\n' < "$out/rail.json" | cut -c1-420 && echo
true
