#!/usr/bin/env bash
# Makes a zip of the staged package for other people to test: C:\Games\Freightbound-test-<date>.zip on the build PC.
#
#   tools/game/share_zip.sh
#
# From C:\Games\WaybillStage (what tools/game/package.sh last built and smoke-tested), without the Saved folder (the
# smokes' own notes and settings), the debug files (*.pdb) and the build manifests, with tools/game/share/README.txt
# (how to start, what it needs, the keys, how to send F8 notes back) and one top folder in the zip. Nothing is uploaded
# anywhere: the player shares the file himself. No GPU is used.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
brun="$repo/tools/buildpc/brun.sh"
commit=$("$brun" "Get-Content 'C:\\Games\\WaybillStage\\Windows\\Waybill\\build-commit.txt'" | tr -d '\r' | tail -1)
[[ -n "$commit" ]] || { echo "no staged package in C:\\Games\\WaybillStage"; exit 1; }
name="Freightbound-test-$(date +%F)"
tmp="$(mktemp)"; trap 'rm -f "$tmp"' EXIT
sed -e "s/@DATE@/$(LC_ALL=C date '+%-d %B %Y')/" -e "s/@COMMIT@/$commit/" -e 's/$/\r/' "$here/share/README.txt" > "$tmp"
"$brun" "New-Item -ItemType Directory -Force 'C:\\Games\\share' | Out-Null"
scp -q "$tmp" "buildpc:C:/Games/share/README.txt"
"$brun" "
  \$dst = 'C:\\Games\\share\\$name'
  robocopy 'C:\\Games\\WaybillStage\\Windows' \$dst /MIR /XD Saved /XF *.pdb Manifest_*.txt /NJH /NJS /NFL /NDL /NP | Out-Null
  Copy-Item -Force 'C:\\Games\\share\\README.txt' \"\$dst\\README.txt\"
  \$zip = 'C:\\Games\\$name.zip'
  if (Test-Path \$zip) { Remove-Item \$zip }
  tar -a -c -f \$zip -C 'C:\\Games\\share' '$name'
  Remove-Item -Recurse -Force 'C:\\Games\\share'
  '{0}: {1:N0} MB, build $commit' -f \$zip, ((Get-Item \$zip).Length / 1MB)
" | tr -d '\r'
