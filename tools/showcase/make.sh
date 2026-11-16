#!/usr/bin/env bash
# The showcase games (tools/showcase/showcase.cpp, docs/design/fleet.md 8), made on the build PC (each is a 32 km region,
# ~1-6 GB while made: never on the small machine). Sends the core, its tools and content to C:\ttd\ws\showcase, compiles the
# region generator and the showcase maker with MSVC, and for each year makes the region (seed 3, 4,096 tiles) a little
# before the year, plays the busy company to 1 January of it, fills in every model of the year, plays ten minutes and
# saves: C:\ttd\showcase\showcase_<year>.wbsave, .json and .log. Run from the repository root.
#   tools/showcase/make.sh [years...]                       default: 1850 1905 1935 1965 1995 2030
#   SHOWCASE_FROM='C:\ttd\showcase\probe_<year>.wbsave' tools/showcase/make.sh 1935 2030   (fill existing saves only: test_<year>.*)
set -euo pipefail
cd "$(dirname "$0")/../.."
years=("${@:-1850 1905 1935 1965 1995 2030}"); read -r -a years <<< "${years[*]}"
ws="${SHOWCASE_WS:-C:\ttd\ws\showcase}"; out="${SHOWCASE_OUT:-C:\ttd\showcase}"   # SHOWCASE_OUT: make them elsewhere first; SHOWCASE_WS: a workspace of your own
tar -cf - core/include core/src core/tools tools/mapgen/region.cpp tools/showcase/showcase.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws,$out | Out-Null\" && tar -xf - -C $ws"
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
fl='/nologo /O2 /std:c++20 /EHsc /permissive- /w /bigobj /Icore\include /Icore\src'
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl $fl core\src\wb_core_unity.cpp tools\mapgen\region.cpp /Feregion.exe >build_region.txt 2>&1 && cl $fl core\src\wb_core_unity.cpp tools\showcase\showcase.cpp /Feshowcase.exe >build_showcase.txt 2>&1\"; if (-not (Test-Path showcase.exe) -or -not (Test-Path region.exe)) { Get-Content build_*.txt | Select-Object -Last 30; exit 1 }; 'built'"
# The region a little before the year: towns grow slowly in a running game, so a region made long before looks old;
# the busy company needs a year or two to build (it has money to spare).
start() { case "$1" in 1850) echo 1850 ;; *) echo $(( $1 - 3 )) ;; esac; }   # 1850: the game ends up in 1853
mkdir -p build/tmp
for y in "${years[@]}"; do
  s=$(start "$y")
  tmp="build/tmp/showcase_$y.ps1"
  yr=$y; [[ "$y" == 1850 ]] && yr=1853   # the game's year (1850's region plays two years); files keep the label
  if [[ -n "${SHOWCASE_FROM:-}" ]]; then
    from="${SHOWCASE_FROM//<year>/$y}"; pre="${SHOWCASE_PREFIX:-test_}"   # by default a test: test_<year>.*, beside the real ones
    printf '%s\r\n' "Set-Location '$ws'" "& .\\showcase.exe '$from' $yr '$out\\$pre$y.wbsave' '$out\\$pre$y.json' ${SHOWCASE_FLAG:---from-save} *> '$out\\$pre$y.log'" "'done' | Set-Content done_$y.txt" > "$tmp"
  else
    printf '%s\r\n' "Set-Location '$ws'" "& .\\region.exe --seed 3 --size 4096 --year $s --out region_$y.wbsave *> region_$y.log" \
      "& .\\showcase.exe region_$y.wbsave $yr '$out\\showcase_$y.wbsave' '$out\\showcase_$y.json' *> '$out\\showcase_$y.log'" "Remove-Item region_$y.wbsave" "'done' | Set-Content done_$y.txt" > "$tmp"
  fi
  scp -q "$tmp" "buildpc:${ws//\\//}/showcase_$y.ps1"; rm -f "$tmp"
done
# Detached processes (WMI-created: jobs and Start-Process die with the SSH session), SHOWCASE_LANES of them (default 1)
# taking the years in turn, below-normal priority (a busy company holds several GB).
lanes="${SHOWCASE_LANES:-1}"
for ((L = 0; L < lanes; ++L)); do
  all="build/tmp/showcase_lane$L.ps1"
  { echo "(Get-Process -Id \$PID).PriorityClass = 'BelowNormal'"; i=0; for y in "${years[@]}"; do (( i % lanes == L )) && echo "Remove-Item $ws\\done_$y.txt -ErrorAction SilentlyContinue"; i=$((i+1)); done
    i=0; for y in "${years[@]}"; do (( i % lanes == L )) && echo "& $ws\\showcase_$y.ps1"; i=$((i+1)); done; } | sed 's/$/\r/' > "$all"
  scp -q "$all" "buildpc:${ws//\\//}/showcase_lane$L.ps1"; rm -f "$all"
  tools/buildpc/brun.sh "(Invoke-CimMethod Win32_Process -MethodName Create -Arguments @{ CommandLine = 'powershell -NoProfile -ExecutionPolicy Bypass -File $ws\\showcase_lane$L.ps1'; CurrentDirectory = '$ws' }).ProcessId"
done
echo "started; logs in $out\\showcase_<year>.log, done markers $ws\\done_<year>.txt"
