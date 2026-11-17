#!/usr/bin/env bash
# The core ctest's entries on the build PC through core-run (MSVC): the test suite, the county maps against their seeds, the
# 8 km county, the autopilot's balance targets. The region entries: tools/water/region_tests.sh.
# tools/water/ctest_buildpc.sh [label]
set -uo pipefail
cd "$(git rev-parse --show-toplevel)"
L="${1:-water}"; fails=0
t() { local name="$1"; shift; if out=$(tools/buildpc/core-run.sh --label "$L" "$@" 2>&1); then echo "ok   $name"; else echo "FAIL $name"; echo "$out" | grep -v "^ok " | tail -25; fails=$((fails+1)); fi; }
t wb_tests tests
t county_matches_its_seed county --check content/maps/marlvale.wbmap --content content --quiet
t county_2050_matches_its_seed county --check content/maps/marlvale_2050.wbmap --guideway content/maps/marlvale_2050_guideway.txt --content content --quiet
t county_512_matches_its_seed county --check content/maps/marlvale_512.wbmap --content content --quiet
t county_coast_matches_its_seed county --check content/maps/sallowwold.wbmap --content content --quiet
t county_coast_512_matches_its_seed county --check content/maps/sallowwold_512.wbmap --content content --quiet
t county_1024_is_made county --seed 5 --size 1024 --quiet --out marlvale_1024.wbmap --content content
t county_1024_loads headless hash marlvale_1024.wbmap --content content
t autopilot_meets_the_balance_targets autopilot --years 6 --quiet --check --map content/maps/marlvale.wbmap --content content --twin-maps content/maps/sallowwold.wbmap,content/maps/marlvale_512.wbmap,content/maps/sallowwold_512.wbmap
echo "ctest entries: $fails failed"
