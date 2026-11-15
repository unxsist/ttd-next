#!/usr/bin/env bash
# The v0.4 smoke's coastal_ship save (core 4): coasters between two quays on Sallowwold's coast (a colliery and a power station placed by the sea);
# paid at least once. Main's core only, on the small machine, from the repository root.
#   tools/smoke/v04/coastal_ship.sh <out dir>        writes <out dir>/coastal_ship.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/coastal_ship_maker"
nice -n 10 g++ -std=c++20 -O1 -Icore/include -Icore/tools core/src/wb_core_unity.cpp core/tools/water_scene.cpp -o "$bin" -lpthread
"$bin" --scene smoke_coast --map content/maps/sallowwold.wbmap --year 1950 --ticks 3000 --content content --out "$out/coastal_ship.wbsave"
rm -f "$bin"
