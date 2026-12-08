#!/usr/bin/env bash
# The step 1a package: syncs the build PC's checkout, makes the demo railway's save (tools/game/make_demo.sh), imports the art (masters rebuilt), builds the editor and game targets, packages into a staging folder on the build PC, runs the steps' smokes (1a, 1b, world, adjust, 1c, the demo title, steps, the chain of 2a, the first age of 2b)
# on that package (3440 x 1440), and when the smoke passes and no Waybill.exe runs from the play folder, copies the
# package into C:\Games\WaybillTest (the player's play folder). Results of the smoke: art/out/game/<label>/.
#
#   tools/game/package.sh [--no-build] [--no-copy] [--label L]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
build=1; copy=1; label=r1a-package; fx=1; art=1
while [[ $# -gt 0 ]]; do
  # --no-import: skip every art import (only code changed since this checkout's last package, minutes ago)
  # --tiles-only: skip the steam, look and audio imports (nothing of theirs changed since this checkout's last package)
  case "$1" in --no-build) build=0 ;; --no-copy) copy=0 ;; --tiles-only) fx=0 ;; --no-import) art=0; fx=0 ;; --label) label="$2"; shift ;; *) echo "unknown option $1"; exit 2 ;; esac; shift
done
export UE_SLOT_LABEL="${UE_SLOT_LABEL:-$label}"
export UE_GAME_DIR=C:/Games/WaybillStage
stage='C:\Games\WaybillStage'; play='C:\Games\WaybillTest'
commit=$(git -C "$repo" rev-parse --short HEAD)
if [[ $build == 1 ]]; then
  # The art's materials, meshes and steam for this checkout, masters rebuilt every time: a checkout that already had
  # older masters kept them otherwise (the first 1a packages had the old water and land materials).
  proj="${UE_BEAST_DIR:-C:/dev/ttd-next}"
  "$repo/tools/buildpc/ue-sync.sh"
  # The demo railway behind the title (the notes of step demo-railway): made by this checkout's core and put into the
  # checkout's game/Content/Data, staged into the package like tune.txt. No save, no package: the title would fall
  # back to an empty new map without a word.
  "$repo/tools/game/make_demo.sh" --checkout "$proj" --label "$label-demo" || { echo "PACKAGE FAILED: the demo railway's save (tools/game/make_demo.sh) could not be made"; exit 1; }
  if [[ $art == 1 ]]; then
  TILES_PROJECT="$proj" "$repo/tools/buildpc/tiles-ue.sh" art/unreal/tiles_assets.py --masters --force | grep -E "TILES_IMPORT_OK|built M_|rror" || true
  # the game's own plain materials under /Game/Wb (fix-2a: M_WbBand, the reserved path's tint, is new; the others are
  # rebuilt the same)
  "$repo/tools/buildpc/ue-editor-python.sh" --no-sync --no-build game/Tools/Editor/wb_materials.py | grep -E "wb_materials: done|rror" || true
  # the people, carts and farm animals (life-2): their own export folder, kept out of the tiles folder on purpose
  TILES_PROJECT="$proj" "$repo/tools/buildpc/tiles-ue.sh" art/unreal/life_assets.py --export=C:/ttd/export-life | grep -E "TILES_IMPORT_OK|rror" || true
  fi
  if [[ $fx == 1 ]]; then
  TILES_PROJECT="$proj" "$repo/tools/buildpc/tiles-ue.sh" art/unreal/steam_fx.py | grep -E "OK|rror" || true
  TILES_PROJECT="$proj" "$repo/tools/buildpc/tiles-ue.sh" art/unreal/look_assets.py | grep -E "LOOK_ASSETS_OK|MISSING|rror" || true
  TILES_PROJECT="$proj" "$repo/tools/buildpc/tiles-ue.sh" art/unreal/audio_assets.py | grep -E "AUDIO_IMPORT_OK|rror" || true   # the sounds, from the build PC's C:/ttd/audio/wav (tools/audio/stage.sh)
  fi
  "$repo/tools/buildpc/ue-build.sh" --no-sync --game
  "$repo/tools/buildpc/ue-package.sh" --no-sync --no-shortcut
fi
# Which commit the package was made from: F8's debug.json reads it.
"$repo/tools/buildpc/brun.sh" "Set-Content -Path '$stage\\Windows\\Waybill\\build-commit.txt' -Value '$commit' -Encoding ascii; 'build-commit: $commit'"
# Every step's smoke runs on the package, each under its own label; one failure leaves the play folder as it is.
for smoke in smoke_1a smoke_1b smoke_world smoke_adjust smoke_1c smoke_demo smoke_chain smoke_age smoke_share smoke_stock smoke_first smoke_first_ask smoke_demand smoke_demand_stall smoke_demand_jam smoke_age2 smoke_age3_turn smoke_age3_oil smoke_age3_cement smoke_age3_big smoke_age3_ready; do     # 2a: smoke_steps left with First steps (ui-shell); 2b: smoke_age (the first age), smoke_share (two trains on one line, signals-2); 3d: smoke_first_ask (smoke_first's part 5), smoke_demand, smoke_demand_stall (demand), smoke_demand_jam (two trains face to face, from the 2026-12-08 newcomer's save on the build PC at C:/ttd/feedback)
  extra=(); [[ $smoke == smoke_demo ]] && extra=(-wbdemo)     # the game loads the demo at start, as without a script
  "$here/run.sh" "$label-$smoke" "$here/scripts/$smoke.txt" --res 3440x1440 --packaged "${extra[@]}"
  out="$repo/art/out/game/$label-$smoke"
  if ! grep -q " 0 failed" "$out/expect.txt" 2>/dev/null; then echo "SMOKE FAILED ($smoke): the play folder is left as it is"; failed=1; [[ ${PACKAGE_KEEP_GOING:-0} == 1 ]] && continue; exit 1; fi
  # fix-2a: no engine stand-in may be drawn in any smoke (sg_band and sg_lamp_back shipped as stand-ins on 2026-11-22:
  # the smokes drew them, nothing looked). standins.txt lists every mesh the game drew without its art.
  if [[ ! -f "$out/standins.txt" ]]; then echo "SMOKE FAILED ($smoke): no standins.txt came back: the play folder is left as it is"; failed=1; [[ ${PACKAGE_KEEP_GOING:-0} == 1 ]] && continue; exit 1; fi
  if [[ -s "$out/standins.txt" ]]; then echo "SMOKE FAILED ($smoke): stand-ins drawn: $(tr '\n' ' ' < "$out/standins.txt"): the play folder is left as it is"; failed=1; [[ ${PACKAGE_KEEP_GOING:-0} == 1 ]] && continue; exit 1; fi
  echo "$smoke passed: $(tail -1 "$out/expect.txt")"
done
# PACKAGE_KEEP_GOING=1 runs every smoke after a failure (to see the whole state of a candidate); a failure still stops the copy.
[[ ${failed:-0} == 0 ]] || { echo "SMOKES FAILED: the play folder is left as it is"; exit 1; }
[[ $copy == 1 ]] || { echo "--no-copy: the package stays in $stage"; exit 0; }
"$repo/tools/buildpc/brun.sh" "
  \$running = @(Get-Process -Name Waybill* -ErrorAction SilentlyContinue | Where-Object { \$_.Path -and \$_.Path.StartsWith('$play', [StringComparison]::OrdinalIgnoreCase) })
  if (\$running.Count) { 'NOT COPIED: Waybill runs from $play (pid ' + ((\$running | ForEach-Object Id) -join ', ') + ')'; exit 3 }
  New-Item -ItemType Directory -Force '$play' | Out-Null
  robocopy '$stage' '$play' /MIR /XD Saved /NJH /NJS /NFL /NDL /NP | Out-Null
  'copied to $play: ' + ((Get-ChildItem '$play' -Recurse -File | Measure-Object -Sum Length).Sum / 1MB).ToString('0') + ' MB, commit $commit'
"
