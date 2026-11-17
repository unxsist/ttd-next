#!/usr/bin/env bash
# The region entries of the core ctest (tools/mapgen/CMakeLists.txt), run on the build PC through core-run.
#   tools/water/region_tests.sh [label]
set -uo pipefail
cd "$(git rev-parse --show-toplevel)"
L="${1:-water-region}"; fails=0
t() { local name="$1"; shift; if out=$(tools/buildpc/core-run.sh --label "$L" region "$@" --content content 2>&1); then echo "ok   $name"; else echo "FAIL $name"; echo "$out" | tail -8; fails=$((fails+1)); fi; }
t region_1024_is_made_and_flown --seed 3 --size 1024 --year 1935 --play
for y in 1905 1965 2030; do t region_1024_is_the_same_twice_$y --seed 5 --size 1024 --year $y --twice; done
for s in 3 7; do t region_2048_ships_can_dock_seed_$s --seed $s --size 2048 --year 1965 --harbours; done
for y in 1850 1905 1935 1965 1990 2030; do t region_1024_buildings_in_their_years_$y --seed 7 --size 1024 --year $y --eras; done
echo "region tests: $fails failed"
