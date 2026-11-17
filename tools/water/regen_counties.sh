#!/usr/bin/env bash
# Writes the county maps again from their seeds on the build PC (after a change to tools/mapgen/county.cpp), into content/maps.
# These are the commands of tools/mapgen/CMakeLists.txt; the map rebuild runs exactly these.
#   tools/water/regen_counties.sh [--label L]
set -euo pipefail
cd "$(git rev-parse --show-toplevel)"
label="${2:-water}"; [[ "${1:-}" == --label ]] || label=water
run() { tools/buildpc/core-run.sh --label "$label" --pull "$1" ${PULL2:+--pull "$PULL2"} county "${@:2}" --out "$1" --quiet | tail -3; }
run content/maps/marlvale.wbmap --seed 5
PULL2=content/maps/marlvale_2050_guideway.txt run content/maps/marlvale_2050.wbmap --seed 5 --era 2050 --guideway content/maps/marlvale_2050_guideway.txt
run content/maps/marlvale_512.wbmap --seed 5 --size 512
run content/maps/sallowwold.wbmap --seed 9 --coast east
run content/maps/sallowwold_512.wbmap --seed 9 --size 512 --coast east
