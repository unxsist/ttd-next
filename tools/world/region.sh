#!/usr/bin/env bash
# Builds the region generator on the build PC (MSVC, the core as Unreal compiles it: wb_core_unity.cpp) and runs it there,
# so 32 km regions are made off the small machine. Hold the build PC first (buildpc wake --hold world).
# tools/world/buildpc_region.sh build
# tools/world/buildpc_region.sh run --seed 3 --size 4096 --year 1965 --out C:/ttd/tmp/world/r.wbsave --preview C:/ttd/tmp/world/r.ppm --scale 4
# Pulls nothing back by itself: scp what you need from C:/ttd/tmp/world/.
set -euo pipefail
cd "$(dirname "$0")/../.."
ws='C:\ttd\ws\world-region'
case "${1:?build|run}" in
  build)
    tools/buildpc/brun.sh "New-Item -ItemType Directory -Force '$ws' | Out-Null; Remove-Item -Recurse -Force '$ws\\src','$ws\\include','$ws\\content' -ErrorAction SilentlyContinue; New-Item -ItemType Directory -Force C:\\ttd\\tmp\\world | Out-Null" >/dev/null
    tar -cf - -C core include src -C ../tools/mapgen region.cpp -C ../.. content/cargo.wbdata content/bridges.wbdata content/objects.wbreg content/vehicles.wbveh \
        content/industries.wbdata content/eras.wbdata content/tiers.wbdata content/airports.wbdata \
      | ssh buildpc "tar -xf - -C $ws"
    tools/buildpc/brun.sh "cd '$ws'; cmd /c 'call \"C:\\Program Files\\Microsoft Visual Studio\\18\\Community\\VC\\Auxiliary\\Build\\vcvars64.bat\" >nul 2>&1 && cl /nologo /O2 /std:c++20 /EHsc /W3 /wd4244 /wd4267 /wd4996 /Iinclude /Isrc src\\wb_core_unity.cpp region.cpp /Fe:region.exe 2>&1' | Select-String -Pattern 'error|warning C4' | Select-Object -First 30; if (Test-Path '$ws\\region.exe') { 'built region.exe' } else { 'BUILD FAILED' }"
    ;;
  run)
    shift
    tools/buildpc/brun.sh "cd '$ws'; Measure-Command { & .\\region.exe --content content $* | Out-Host } | ForEach-Object { 'wall ' + [int]\$_.TotalSeconds + ' s' }"
    ;;
esac
