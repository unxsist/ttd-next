#!/usr/bin/env bash
# Builds tools/brand/cards_scene.cpp with the simulation core on the build PC (tools/buildpc/core-build.ps1) and makes the
# card saves there, one per era, in C:\ttd\ws\core-brand\cards\ (saves stay on the build PC; the shot lists come back to
# art/out/brand/cards/).
#   tools/brand/cards_scene.sh [--ship-all] [era...]      era: 1905 1935 1965 2000 2045 (default all), air1935 air1965 air2000
set -euo pipefail
cd "$(dirname "$0")/../.."
ws="C:/ttd/ws/core-brand"
filter() { grep -v -i "post-quantum\|store now\|server may need" || true; }
if [[ "${1:-}" == --ship-all ]]; then
  shift
  git ls-files -c -m -o --exclude-standard -- core content tools/brand | sort -u | while read -r f; do [[ -f "$f" ]] && echo "$f"; done > build/tmp/brand_ship.txt
else
  git ls-files -c -m -o --exclude-standard -- tools/brand | sort -u > build/tmp/brand_ship.txt
fi
ssh buildpc "if not exist ${ws//\//\\}\\cards mkdir ${ws//\//\\}\\cards" 2>&1 | filter
tar -czf - -T build/tmp/brand_ship.txt | ssh buildpc "tar -xzf - -C $ws" 2>&1 | filter
scp -q tools/buildpc/core-build.ps1 "buildpc:$ws/core-build.ps1" 2>&1 | filter
eras=("$@"); [[ ${#eras[@]} -eq 0 ]] && eras=(1905 1935 1965 2000 2045 air1935 air1965 air2000)
declare -A FROM=([1905]=1850 [1935]=1918 [1965]=1950 [2000]=1990 [2045]=2030)
declare -A AIR=([1905]=none [1935]=airfield,airport_1930 [1965]=airport_1960 [2000]=airport_2000 [2045]=none)
runs=""
AIRMAP="${AIRMAP:-content/maps/marlvale_512.wbmap}"
for e in "${eras[@]}"; do
  if [[ "$e" == air* ]]; then   # air<year>: the era's airports alone, on a bigger map (an international airport is 2 km long)
    y="${e#air}"
    runs="$runs
  & '$ws/bin/cards_scene.exe' --map $AIRMAP --year $y --from ${FROM[$y]} --airports ${AIR[$y]} --only-air 1 --air-spread ${AIR_SPREAD:-6} --out cards/cards_$e.wbsave --shots cards/cards_$e.txt 2>&1 | Out-String | Write-Output"
  else
    runs="$runs
  & '$ws/bin/cards_scene.exe' --map content/maps/marlvale.wbmap --year $e --from ${FROM[$e]} --airports none --out cards/cards_$e.wbsave --shots cards/cards_$e.txt 2>&1 | Out-String | Write-Output"
  fi
done
tools/buildpc/brun.sh "
  \$ErrorActionPreference = 'Continue'
  & '$ws/core-build.ps1' -Ws '$ws' -Tool cards_scene -Sources 'tools/brand/cards_scene.cpp'
  if (\$LASTEXITCODE -ne 0) { 'BUILD FAILED'; exit 1 }
  Set-Location '$ws'
  $runs
  exit 0" 2>&1 | filter
mkdir -p art/out/brand/cards
for y in "${eras[@]}"; do scp -q "buildpc:$ws/cards/cards_$y.txt" art/out/brand/cards/ 2>&1 | filter || true; done
ls art/out/brand/cards/
