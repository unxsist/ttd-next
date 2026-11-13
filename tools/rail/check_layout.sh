#!/usr/bin/env bash
# Builds the core and the rail layout check on the small machine and runs it.
#   tools/rail/check_layout.sh [test|stress|<map name, e.g. hollowbrook>] [seconds]
set -euo pipefail
repo="$(cd "$(dirname "$0")/../.." && pwd)"
build="${WB_RAIL_BUILD:-$repo/build/rail-check}"
mkdir -p "$build"
cmake -S "$repo/core" -B "$build/core" -G Ninja >/dev/null
cmake --build "$build/core" --target wb_core >/dev/null
g++ -std=c++20 -O2 -I"$repo/core/include" -I"$repo/game/Source/WaybillCore/Public" \
  "$repo/tools/rail/check_layout.cpp" "$repo/game/Source/WaybillCore/Private/WbRailSim.cpp" "$build/core/libwb_core.a" -lpthread -o "$build/check_layout"
"$build/check_layout" "$repo/content" "${1:-test}" "${2:-200}"
