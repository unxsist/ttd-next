#!/usr/bin/env bash
# The v0.4 smoke's two_airports save (core 5): the 32 km region (seed 3, 1935), two 1930s airports 35 km apart
# by a city and a market town, four twins on the line, saved once the first fare is paid (the others in the air).
# Main's core only, on the small machine, from the repository root.
#   tools/smoke/v04/two_airports.sh <out dir>        writes <out dir>/two_airports.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/two_airports_maker"
nice -n 10 g++ -std=c++20 -O2 -Icore/include -Icore/src core/src/wb_core_unity.cpp tools/mapgen/region.cpp -o "$bin" -lpthread
"$bin" --seed 3 --size 4096 --year 1935 --content content --play-save "$out/two_airports.wbsave"
rm -f "$bin"
