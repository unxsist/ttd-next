#!/usr/bin/env bash
# Rebuilds only the ground's materials (M_Terrain, M_Water, M_GroundCover) on the build PC: the quick loop
# for work on the land. Their files are deleted first: rebuilding a material in place leaves its
# old output nodes behind ("The material can contain only one Single Layer Water Material node").
#   tools/ground/materials.sh [--no-sync]
# Environment: see tools/buildpc/ue-common.sh. The season collection and function of the last full
# build (tools/buildpc/ue-materials.sh) are used as they are.
set -euo pipefail
source "$(dirname "$0")/../buildpc/ue-common.sh"
[[ "${1:-}" == "--no-sync" ]] || "$(dirname "$0")/../buildpc/ue-sync.sh"
ue_ps "
  \$dir = Join-Path (Get-Location) 'Content\\Generated\\Materials'
  Remove-Item (Join-Path \$dir 'M_Terrain.uasset'), (Join-Path \$dir 'M_Water.uasset'), (Join-Path \$dir 'M_GroundCover.uasset') -Force -ErrorAction SilentlyContinue
  & .\\Tools\\Pc\\editor-python.ps1 -Script Tools\\Editor\\build_ground.py
" | grep -E "===|Error|Traceback|exit:" | grep -v "terrain slice" | sed 's/^\[[^]]*\]\[[ 0-9]*\]//' | cut -c1-300
