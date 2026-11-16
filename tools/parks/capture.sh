#!/usr/bin/env bash
# Captures the parks shot lists from the showcase saves: tools/parks/capture.sh <tag> [runs...]
# A run is shots/parks_<run>.txt (its year: the first four characters) with shots/parks_<run>.tune, which puts the start
# camera in the middle of the shots: in a capture the ground's fine fields (the parks' paths, wear, margins) cover 2 km
# round the start camera only (AWbTerrain::FollowGround follows the camera pawn, which the shots do not move).
# Frames: game/Saved/cycles/parks_<tag>_<run>/frame_<s>.jpg, one per shot (6 s into each 8 s shot).
set -uo pipefail
cd "$(dirname "$0")/../.."
tag="${1:?tag}"; shift
runs=("$@"); [[ $# -eq 0 ]] && runs=(1914 1943 1943b 1972 2039)
declare -A save=([1914]=1905 [1943]=1935 [1972]=1965 [1995]=1995 [2039]=2030)
for r in "${runs[@]}"; do
  y="${r:0:4}"; label="parks_${tag}_$r"
  n=$(grep -c '^shot' "tools/parks/shots/parks_$r.txt")
  tools/rail/run.sh "$label" capture $((n * 8 + 1)) --res 1920x1080 --tune "$PWD/tools/parks/shots/parks_$r.tune" --shots "$PWD/tools/parks/shots/parks_$r.txt" "-load=C:/ttd/showcase/showcase_${save[$y]}.wbsave"
  ts=(); for ((i = 0; i < n; i++)); do ts+=("$((i * 8 + 6)).0167"); done
  tools/rail/frames.sh "$label" --width 1920 "${ts[@]}"
done
