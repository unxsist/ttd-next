#!/usr/bin/env bash
# The v0.4 smoke's road_buses save (core 1): Marlvale in 1905 with a cross-town bus line in Madderbridge (three
# buses), buses from Madderbridge to Elmby, and steam lorries carrying coal from the colliery to the power station
# over a player-built road bridge; every vehicle running and the lines paid. Main's core only, on the small machine, from the
# repository root (core/tools/road_scene.cpp).
#   tools/smoke/v04/road_buses.sh <out dir>        writes <out dir>/road_buses.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/road_buses_maker"
nice -n 10 g++ -std=c++20 -O1 -Icore/include -Icore/src core/src/wb_core_unity.cpp core/tools/road_scene.cpp -o "$bin" -lpthread
"$bin" content/maps/marlvale.wbmap content "$out/road_buses.wbsave" 240
rm -f "$bin"
