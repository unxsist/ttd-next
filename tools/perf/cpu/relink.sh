#!/usr/bin/env bash
# A code-only change measured without a new cook: sync this branch to the build PC's ground checkout, compile the editor and
# the game target (the build slot only, which runs beside games), and move the new game executable into the package
# (C:\Games\WaybillPerfCpu), with the checkout's content/ data files. Only for changes to C++ (game/Source, core): content, materials or the importer need
# tools/buildpc/ue-package.sh. Windows' verdict on the new executable is waited for by build.ps1; the file is moved, not
# copied (a copy of an accepted file can be refused again).
#   tools/perf/cpu/relink.sh
set -euo pipefail
cd "$(dirname "$0")/../../.."
source tools/mem/ue-env.sh
export UE_SLOT_LABEL=perf-cpu UE_GAME_DIR=C:/Games/WaybillPerfCpu   # (tools/mem/ue-env.sh sets its own WaybillMem)
tools/buildpc/ue-build.sh --game
gwin="${UE_GAME_DIR//\//\\}"; cwin="${UE_BEAST_DIR//\//\\}"
tools/buildpc/brun.sh "if (Get-Process Waybill* -ErrorAction SilentlyContinue | Where-Object { \$_.Path -like '$gwin*' }) { 'a game from the package is running: not replaced'; exit 1 }
  \$src = '$cwin\\game\\Binaries\\Win64\\Waybill.exe'; \$dst = '$gwin\\Windows\\Waybill\\Binaries\\Win64\\Waybill.exe'
  if (-not (Test-Path \$src)) { 'no new executable'; exit 1 }
  Move-Item -Force \$src \$dst; 'package executable: ' + (Get-Item \$dst).LastWriteTime + ', commit ' + (git -C '$cwin' rev-parse --short HEAD)
  # the core's data files go with its code (a newer core may not read older ones)
  robocopy '$cwin\\content' '$gwin\\Windows\\Waybill\\Content\\Data\\content' /MIR /NFL /NDL /NJH /NJS /NP | Out-Null; 'content/ copied'" 2>&1 | grep -v -i "quantum\|store now\|server may"
