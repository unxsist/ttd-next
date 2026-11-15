#!/usr/bin/env bash
# The simulation tick by part on the build PC (tickprof.cpp): sends the core and content, compiles with MSVC, runs it on each
# save named (paths on the build PC), one after another at below-normal priority. Run from the repository root.
#   tools/perf/saves/tickprof.sh <ticks> 'C:\ttd\perf\saves\busy_1965.wbsave' [...]
set -euo pipefail
cd "$(dirname "$0")/../../.."
ticks="${1:?ticks}"; shift
ws='C:\ttd\ws\core-tick'
tar -cf - core/include core/src core/tools tools/perf/tick/tickprof.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws | Out-Null\" && tar -xf - -C $ws" 2>/dev/null
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
runs=""; for s in "$@"; do runs+="& .\\tickprof.exe '$s' $ticks; "; done
[[ -n "${TICKPROF_SAMPLE:-}" ]] && runs="\$env:TICKPROF_SAMPLE='1'; $runs"
[[ -n "${TICKPROF_FOCUS:-}" ]] && runs="\$env:TICKPROF_FOCUS='$TICKPROF_FOCUS'; $runs"
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl /nologo /O2 /Zi /bigobj /std:c++20 /EHsc /permissive- /w /Icore\include /Icore\src tools\perf\tick\tickprof.cpp /Fetickprof.exe >build.txt 2>&1\"; if (-not (Test-Path tickprof.exe)) { Get-Content build.txt | Select-Object -Last 20; exit 1 }; (Get-Process -Id \$PID).PriorityClass = 'BelowNormal'; $runs" 2>&1 | grep -v -i "quantum\|store now\|server may"
