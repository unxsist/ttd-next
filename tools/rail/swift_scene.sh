#!/usr/bin/env bash
# RETIRED with its scene (tools/rail/scenes/swift_centre.txt): it fits only the county before the core's 2050 round. For a
# 2050 Swift take, use the autopilot's own 2050 game (step 1 below gives it as decades_2050.wbsave). WB_OLD_COUNTY=1 runs it
# anyway (step 2 then stops at the first station, on the current county).
#
# Makes the 2050 Swift scene (tools/rail/scenes/swift_centre.txt) from scratch on the small machine:
#   tools/rail/swift_scene.sh <out dir>
# 1. the core's decades autopilot plays the 4 km county from 1905 to 2050 and saves its game (a copy of
#    core/tools/autopilot.cpp that writes World::save_snapshot to $WB_SAVE at the end; the core's tool has no --save);
# 2. tools/rail/scene.cpp applies the scene with the player's commands and saves the result.
# The game loads it with -load=<file> (a bare name is looked for in game/Saved/Games).
set -euo pipefail
if [[ "${WB_OLD_COUNTY:-0}" != 1 ]]; then
  echo "swift_scene.sh: retired (the scene fits the county before 2018e69); use the autopilot's decades_2050.wbsave, or set WB_OLD_COUNTY=1" >&2
  exit 2
fi
cd "$(dirname "$0")/../.."
out="${1:?out dir}"; mkdir -p "$out"
cmake --build build/core --target wb_core > /dev/null
cp core/tools/autopilot.cpp "$out/autopilot_save.cpp"
python3 - "$out/autopilot_save.cpp" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "    if (!check) return out;\n    // The targets"
new = ("    if (const char* save = std::getenv(\"WB_SAVE\")) {\n        std::vector<u8> bytes;\n        w.save_snapshot(bytes);\n"
       "        if (FILE* f = std::fopen(save, \"wb\")) { std::fwrite(bytes.data(), 1, bytes.size(), f); std::fclose(f); }\n    }\n" + old)
assert s.count(old) == 1, "autopilot.cpp changed: update tools/rail/swift_scene.sh"
open(p, "w").write("#include <cstdlib>\n" + s.replace(old, new))
PY
g++ -std=c++20 -O2 -Icore/include -Icore/src "$out/autopilot_save.cpp" build/core/libwb_core.a -o "$out/autopilot_save" -lpthread
g++ -std=c++20 -O2 -Icore/include tools/rail/scene.cpp build/core/libwb_core.a -o "$out/scene" -lpthread
WB_SAVE="$out/decades_2050.wbsave" "$out/autopilot_save" --map content/maps/marlvale_512.wbmap --until 2050 --quiet > "$out/autopilot.log" 2>&1 || true
sed -e "s|{base}|$out/decades_2050.wbsave|; s|{out}|$out/swift_centre.wbsave|" tools/rail/scenes/swift_centre.txt > "$out/swift_centre.txt"
"$out/scene" "$out/swift_centre.txt"
