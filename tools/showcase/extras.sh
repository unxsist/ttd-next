#!/usr/bin/env bash
# The showcase games' extras (tools/showcase/extras.cpp) on the build PC: compiles it with MSVC, then for each year reads the
# finished C:\ttd\showcase\showcase_<year>.wbsave and writes C:\ttd\showcase\extra\showcase_<year>.wbsave and .log
# (fleet copies the good ones over its own). Detached (WMI-created), EXTRAS_LANES at a time (default 3), below normal.
#   tools/showcase/extras.sh [years...]        default: 1850 1905 1935 1965 1995 2030 2048
set -euo pipefail
cd "$(dirname "$0")/../.."
years=("${@:-1850 1905 1935 1965 1995 2030 2048}"); read -r -a years <<< "${years[*]}"
ws="${EXTRAS_WS:-C:\ttd\ws\extras}"; src="${EXTRAS_SRC:-C:\ttd\showcase}"; out="${EXTRAS_OUT:-C:\ttd\showcase\extra}"   # EXTRAS_*: your own workspace and folders
tar -cf - core/include core/src core/tools tools/showcase/extras.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws,$out | Out-Null\" && tar -xf - -C $ws"
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
fl='/nologo /O2 /std:c++20 /EHsc /permissive- /w /bigobj /Icore\include /Icore\src'
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl $fl core\src\wb_core_unity.cpp tools\showcase\extras.cpp /Feextras.exe >build_extras.txt 2>&1\"; if (-not (Test-Path extras.exe)) { Get-Content build_extras.txt | Select-Object -Last 30; exit 1 }; 'built'" 2>&1 | grep -v -i "quantum\|store now\|server may"
lanes="${EXTRAS_LANES:-3}"
mkdir -p build/tmp
for ((L = 0; L < lanes; ++L)); do
  f="build/tmp/extras_lane$L.ps1"
  { echo "(Get-Process -Id \$PID).PriorityClass = 'BelowNormal'"; echo "Set-Location '$ws'"
    i=0; for y in "${years[@]}"; do
      if (( i % lanes == L )); then
        yr=$y; [[ "$y" == 1850 ]] && yr=1853
        echo "Remove-Item '$out\\done_$y.txt' -ErrorAction SilentlyContinue"
        echo "& .\\extras.exe '$src\\showcase_$y.wbsave' $yr '$out\\showcase_$y.wbsave' '$out\\showcase_$y.log' ${EXTRAS_FLAGS:-} *> '$out\\showcase_$y.out'"
        echo "'done' | Set-Content '$out\\done_$y.txt'"
      fi
      i=$((i+1)); done; } | sed 's/$/\r/' > "$f"
  scp -q "$f" "buildpc:${ws//\\//}/extras_lane$L.ps1"; rm -f "$f"
  tools/buildpc/brun.sh "(Invoke-CimMethod Win32_Process -MethodName Create -Arguments @{ CommandLine = 'powershell -NoProfile -ExecutionPolicy Bypass -File $ws\\extras_lane$L.ps1'; CurrentDirectory = '$ws' }).ProcessId" 2>&1 | grep -v -i "quantum\|store now\|server may"
done
echo "started; logs $out\\showcase_<year>.log, done markers $out\\done_<year>.txt"
