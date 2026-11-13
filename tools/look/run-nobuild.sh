#!/usr/bin/env bash
# tools/buildpc/ue-cycle.sh --editor without the compile: syncs game/ (shot lists, tune files) and
# runs the editor binary that is already built. For look iterations that change no C++.
#   tools/look/run-nobuild.sh <label> capture|perf|shots <seconds> [ue-cycle options] [--shots <file>] [--no-sync] [game args...]
set -euo pipefail
cd "$(dirname "$0")/../.."
source tools/look/env.sh
source tools/buildpc/ue-common.sh
label="${1:?label}"; mode="${2:?mode}"; seconds="${3:?seconds}"; shift 3
tune=""; shots=""; sync=1; pulls=(); extra=""; resx=2560; resy=1440; fps=60
while [[ $# -gt 0 ]]; do
  case "$1" in
    --tune) tune="$2"; shift ;;
    --shots) shots="$2"; shift ;;
    --no-sync) sync=0 ;;
    --pull) pulls+=("$2"); shift ;;
    --res) resx="${2%x*}"; resy="${2#*x}"; shift ;;
    --fps) fps="$2"; shift ;;
    *) extra="$extra $1" ;;
  esac; shift
done
extra="${extra# }"
out="$UE_REPO/game/Saved/cycles/$label"; rm -rf "$out"; mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
[[ $sync == 1 ]] && tools/buildpc/ue-sync.sh
ue_ps "New-Item -ItemType Directory -Force '$remote' | Out-Null; Remove-Item '$remote/tune.txt','$remote/shots.txt' -ErrorAction SilentlyContinue; exit 0" >/dev/null
[[ -n "$tune" ]] && scp -q "$tune" "buildpc:$remote/tune.txt"
[[ -n "$shots" ]] && scp -q "$shots" "buildpc:$remote/shots.txt"
ue_ps "& .\\Tools\\Pc\\run.ps1 -Label '$label' -Mode $mode -Seconds $seconds -ResX $resx -ResY $resy -Fps $fps -Extra '$extra' -Editor; exit 0" | tee "$out/run.txt"
for f in sheet.jpg report.json summary.txt stills.txt; do scp -q "buildpc:$remote/$f" "$out/$f" 2>/dev/null || true; done
for p in "${pulls[@]:-}"; do
  [[ -z "$p" ]] && continue
  if [[ "$p" == all ]]; then scp -q "buildpc:$remote/stills/*.jpg" "$out/" 2>/dev/null || true
  else scp -q "buildpc:$remote/stills/*_$p.jpg" "$out/" 2>/dev/null || true; fi
done
[[ -f "$out/summary.txt" ]] && { echo "--- log summary"; sed 's/^\[[^]]*\]\[[ 0-9]*\]//' "$out/summary.txt" | cut -c1-240 | tail -40; }
echo "results: $out   (video and frames: the build PC $remote)"
