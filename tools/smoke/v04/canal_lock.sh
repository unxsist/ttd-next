#!/usr/bin/env bash
# The v0.4 smoke's canal_lock save (core 4): a barge through the weir lock on Marlvale's river (coal from the colliery, a lorry stop joined to a river quay, to the power station), and a canal with its own lock off the lower river with boats on it;
# paid at least once. Main's core only, on the small machine, from the repository root.
#   tools/smoke/v04/canal_lock.sh <out dir>        writes <out dir>/canal_lock.wbsave
set -euo pipefail
out="${1:?out dir}"
mkdir -p "$out"
bin="$out/canal_lock_maker"
nice -n 10 g++ -std=c++20 -O1 -Icore/include -Icore/tools core/src/wb_core_unity.cpp core/tools/water_scene.cpp -o "$bin" -lpthread
"$bin" --scene smoke_canal --map content/maps/marlvale.wbmap --ticks 3000 --content content --out "$out/canal_lock.wbsave"
rm -f "$bin"
