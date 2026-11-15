#!/usr/bin/env bash
# The swarm save (swarm.cpp) on the build PC: sends the core and content, compiles with MSVC, runs it detached (a
# WMI-created process: it outlives the SSH session) at below-normal priority, waits for it, prints its log.
# Results in C:\ttd\perf\saves\busy_<name>.wbsave and .json. Run from the repository root.
# tools/perf/tick/swarm.sh <name> <in save on the build PC> [rail lines] [trains a line] [bus towns] [buses a line]
set -euo pipefail
cd "$(dirname "$0")/../../.."
name="${1:?name}"; in="${2:?input save}"; shift 2
ws='C:\ttd\ws\core-swarm'; out='C:\ttd\perf\saves'
tar -cf - core/include core/src core/tools tools/perf/tick/swarm.cpp content \
  | ssh buildpc "powershell -NoProfile -Command \"Remove-Item -Recurse -Force $ws -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force $ws | Out-Null\" && tar -xf - -C $ws" 2>/dev/null
vc='call ""C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"" >nul 2>&1'
tools/buildpc/brun.sh "cd $ws; cmd /c \"$vc && cl /nologo /O2 /std:c++20 /EHsc /permissive- /w /Icore\include /Icore\src core\src\wb_core_unity.cpp tools\perf\tick\swarm.cpp /Feswarm.exe >build.txt 2>&1\"; if (-not (Test-Path swarm.exe)) { Get-Content build.txt | Select-Object -Last 20; exit 1 }; 'built'" 2>&1 | grep -v -i "quantum\|store now\|server may"
printf '%s\r\n' "(Get-Process -Id \$PID).PriorityClass = 'BelowNormal'" "Set-Location '$ws'" "& .\\swarm.exe '$in' '$out\\busy_$name.wbsave' '$out\\busy_$name.json' $* *> swarm.log" "'done' | Set-Content done.txt" > build/tmp/swarm_run.ps1
scp -q build/tmp/swarm_run.ps1 "buildpc:${ws//\\//}/run.ps1"; rm -f build/tmp/swarm_run.ps1
tools/buildpc/brun.sh "Remove-Item $ws\\done.txt -ErrorAction SilentlyContinue; (Invoke-CimMethod Win32_Process -MethodName Create -Arguments @{ CommandLine = 'powershell -NoProfile -ExecutionPolicy Bypass -File $ws\\run.ps1'; CurrentDirectory = '$ws' }).ProcessId" 2>&1 | grep -v -i "quantum\|store now\|server may"
for i in $(seq 1 240); do
  ssh buildpc "if exist $ws\\done.txt echo y" 2>/dev/null | grep -q y && break
  sleep 30
done
ssh buildpc "powershell -NoProfile -Command Get-Content $ws\\swarm.log" 2>/dev/null | tail -30
