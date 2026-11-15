#!/usr/bin/env bash
# The camera targets of saves already made, written again (busy --targets): the biggest town, the busiest station's
# platforms, the main street, the first train, plane, ship, road vehicle. On the build PC; run from the repository root.
#   tools/perf/saves/targets.sh [names...]        default: busy_1905 busy_1965 busy_2030 (in C:\ttd\perf\saves)
set -euo pipefail
cd "$(dirname "$0")/../../.."
names=("${@:-busy_1905 busy_1965 busy_2030}"); read -r -a names <<< "${names[*]}"
ws='C:\ttd\ws\perf-targets'; out='C:\ttd\perf\saves'
tar -cf - core/include core/src core/tools tools/perf/saves/busy.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws | Out-Null\" && tar -xf - -C $ws" 2>/dev/null
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
runs=""; for n in "${names[@]}"; do runs+="& .\\busy.exe --targets '$out\\$n.wbsave' - '$out\\$n.json'; Get-Content '$out\\$n.json'; "; done
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl /nologo /O2 /std:c++20 /EHsc /permissive- /w /Icore\include /Icore\src core\src\wb_core_unity.cpp tools\perf\saves\busy.cpp /Febusy.exe >build.txt 2>&1\"; if (-not (Test-Path busy.exe)) { Get-Content build.txt | Select-Object -Last 20; exit 1 }; (Get-Process -Id \$PID).PriorityClass = 'BelowNormal'; $runs" 2>&1 | grep -v -i "quantum\|store now\|server may"
