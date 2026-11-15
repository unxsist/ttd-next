#!/usr/bin/env bash
# The v0.4 smoke's bus_feeds_train save (core 2): Marlvale under destinations, three years of the autopilot with
# core 1's road company; town buses feed Madderbridge's railway station and people change between bus and train.
# Main's core only, on the small machine, from the repository root.
#   tools/smoke/v04/bus_feeds_train.sh <out dir>        writes <out dir>/bus_feeds_train.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/bus_feeds_train_maker"
nice -n 10 g++ -std=c++20 -O1 -Icore/include -Icore/src -Icore/tools core/src/wb_core_unity.cpp tools/smoke/v04/bus_feeds_train.cpp -o "$bin" -lpthread
"$bin" content/maps/marlvale.wbmap "$out/bus_feeds_train.wbsave"
rm -f "$bin"
