#!/usr/bin/env bash
# The performance gate's saves, made on the build PC (never on the small machine: each is a 32 km region, ~1 GB while made).
# Sends the core, its tools and content to C:\ttd\ws\perf-saves, compiles the region generator and the busy maker
# with MSVC, and makes the region (seed 3, 4,096 tiles) some years before each wanted year, then plays the autopilot's
# busy company (busy.cpp) on it to 1 January of that year. Results in C:\ttd\perf\saves\busy_<year>.wbsave and
# .json (the camera targets perf-gpu's paths read). Run from the repository root.
#   tools/perf/saves/make.sh [years...]        default: 1905 1965 2030
set -euo pipefail
cd "$(dirname "$0")/../../.."
years=("${@:-1905 1965 2030}"); read -r -a years <<< "${years[*]}"
ws='C:\ttd\ws\perf-saves'; out='C:\ttd\perf\saves'
tar -cf - core/include core/src core/tools tools/mapgen/region.cpp tools/perf/saves/busy.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws,$out | Out-Null\" && tar -xf - -C $ws"
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
fl='/nologo /O2 /std:c++20 /EHsc /permissive- /w /Icore\include /Icore\src'
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl $fl core\src\wb_core_unity.cpp tools\mapgen\region.cpp /Feregion.exe >build_region.txt 2>&1 && cl $fl core\src\wb_core_unity.cpp tools\perf\saves\busy.cpp /Febusy.exe >build_busy.txt 2>&1\"; if (-not (Test-Path busy.exe) -or -not (Test-Path region.exe)) { Get-Content build_*.txt | Select-Object -Last 30; exit 1 }; 'built'"
# Start year of each region: ten to fifteen years before (the company needs the years to grow).
start() { case "$1" in 1905) echo 1895 ;; 1965) echo 1950 ;; 2030) echo 2015 ;; *) echo $(( $1 - 12 )) ;; esac; }
# One detached process (WMI-created: jobs and Start-Process die with the SSH session) for the years one after another,
# below normal priority: a busy maker holds ~6 GB, and three at once left the build PC without memory for the Unreal queue.
for y in "${years[@]}"; do
  s=$(start "$y")
  tmp="build/tmp/perf_save_$y.ps1"; mkdir -p build/tmp
  printf '%s\r\n' "Set-Location '$ws'" "& .\\region.exe --seed 3 --size 4096 --year $s --out region_$s.wbsave *> region_$y.log" \
    "& .\\busy.exe region_$s.wbsave $y '$out\\busy_$y.wbsave' '$out\\busy_$y.json' *> busy_$y.log" "Remove-Item region_$s.wbsave" "'done' | Set-Content done_$y.txt" > "$tmp"
  scp -q "$tmp" "buildpc:${ws//\\//}/save_$y.ps1"; rm -f "$tmp"
done
all="build/tmp/perf_save_all.ps1"
{ echo "(Get-Process -Id \$PID).PriorityClass = 'BelowNormal'"; for y in "${years[@]}"; do echo "Remove-Item $ws\\done_$y.txt -ErrorAction SilentlyContinue"; done; for y in "${years[@]}"; do echo "& $ws\\save_$y.ps1"; done; } | sed 's/$/\r/' > "$all"
scp -q "$all" "buildpc:${ws//\\//}/save_all.ps1"; rm -f "$all"
tools/buildpc/brun.sh "(Invoke-CimMethod Win32_Process -MethodName Create -Arguments @{ CommandLine = 'powershell -NoProfile -ExecutionPolicy Bypass -File $ws\\save_all.ps1'; CurrentDirectory = '$ws' }).ProcessId" >/dev/null
for i in $(seq 1 120); do
  n=0; for y in "${years[@]}"; do ssh buildpc "if exist ${ws}\\done_$y.txt echo y" 2>/dev/null | grep -q y && n=$((n+1)); done
  [[ $n == ${#years[@]} ]] && break; sleep 30
done
for y in "${years[@]}"; do echo "year $y:"; ssh buildpc "powershell -NoProfile -Command Get-Content ${ws}\\busy_$y.log" 2>/dev/null | grep -E "^busy:|cannot|FAILED|said" | sed 's/^/  /'; done
ssh buildpc "dir $out" 2>/dev/null | grep busy_
