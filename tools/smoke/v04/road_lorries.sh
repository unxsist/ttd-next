#!/usr/bin/env bash
# The v0.4 smoke's road_lorries save (core 3): oil lorries on core 1's roads from Marlvale's oil wells to the
# refinery (the nearest new-chain pair), loading at a lorry bay, paid at least once. Main's core only, on the small machine, from the repository root.
#   tools/smoke/v04/road_lorries.sh <out dir>        writes <out dir>/road_lorries.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/road_lorries_maker"
nice -n 10 g++ -std=c++20 -O1 -Icore/include core/src/wb_core_unity.cpp tools/smoke/v04/road_lorries.cpp -o "$bin" -lpthread
"$bin" content/maps/marlvale.wbmap "$out/road_lorries.wbsave"
rm -f "$bin"
