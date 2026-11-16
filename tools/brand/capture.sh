#!/usr/bin/env bash
# The build cards' stills of one era on the build PC: the game (editor binary, -game, the brand checkout of env.sh) loads
# the era's card save (tools/brand/cards_scene.sh) and an interface script (tools/brand/cards_script.py) puts the
# camera on each item. The PNG stills stay on the build PC (C:\ttd\captures-brand\cards_<era>\ui\); only the run log
# comes back to art/out/brand/cards/.
#   tools/brand/capture.sh <era> [--res 1600x1000] [--pitch 42]
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/env.sh"
source "$here/../buildpc/ue-common.sh"
era="${1:?era}"; shift
resx=1600; resy=1000; pitch=42
while [[ $# -gt 0 ]]; do
  case "$1" in --res) resx="${2%x*}"; resy="${2#*x}"; shift ;; --pitch) pitch="$2"; shift ;; esac; shift
done
label="cards_$era"
out="$UE_REPO/art/out/brand/cards"; mkdir -p "$out"
load="'-load=C:\\ttd\\ws\\core-brand\\cards\\cards_$era.wbsave'"
if [[ "$era" == dock ]]; then   # the dock's cards in a game (the 1965 card save)
  cp "$here/dock_script.txt" "$out/script_$era.txt"; load="'-load=C:\\ttd\\ws\\core-brand\\cards\\cards_1965.wbsave'"
  [[ $resx == 1600 ]] && { resx=2560; resy=1440; }
elif [[ "$era" == menu ]]; then   # the main menu and the credits, as the player's game starts (the newest save's world, or Marlvale)
  cp "$here/menu_script.txt" "$out/script_$era.txt"; load="'-wbplainstart'"
  [[ $resx == 1600 ]] && { resx=2560; resy=1440; }
else
  # ONLY="land remove": just those items' stills (the others stay as they are in the capture folder)
  if [[ -n "${ONLY:-}" ]]; then grep -E "^($(tr ' ' '|' <<< "$ONLY")) " "$out/cards_$era.txt" > "$out/only_$era.txt"; else cp "$out/cards_$era.txt" "$out/only_$era.txt"; fi
  python3 "$here/cards_script.py" "$out/only_$era.txt" "$pitch" > "$out/script_$era.txt"
fi
remote="$UE_CAPTURE_DIR/$label"
ue_ps "New-Item -ItemType Directory -Force '$remote' | Out-Null; if (-not '${ONLY:-}') { Remove-Item -Recurse -Force '$remote/ui' -ErrorAction SilentlyContinue }; exit 0" >/dev/null
scp -q "$out/script_$era.txt" "buildpc:$remote/script.txt"
ue_ps "
  . .\\Tools\\Pc\\env.ps1
  \$out = '$remote' -replace '/', '\\'
  & .\\Tools\\Pc\\stage-data.ps1 | Out-Null
  \$a = @(\"\`\"\$Uproject\`\"\", '-game', '-RenderOffscreen', '-resx=$resx', '-resy=$resy', '-windowed', '-unattended', '-nosplash', '-nosound', '-log', \"-abslog=\$out\\Waybill.log\", \"-wbout=\$out\", \"-wbuiscript=\$out\\script.txt\", $load)
  \$t = Get-Date
  \$p = Start-Process \"\$UERoot\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe\" -ArgumentList \$a -PassThru
  if (-not \$p.WaitForExit(1500000)) { \$p.Kill(); 'TIMEOUT: killed' }
  'run: ' + [int]((Get-Date) - \$t).TotalSeconds + ' s, exit ' + \$p.ExitCode
  if (Test-Path \"\$out\\Waybill.log\") { Get-Content \"\$out\\Waybill.log\" | Select-String -Pattern 'LogWb: (load|ui script)|Error:|Fatal|Assertion' | Select-Object -Last 30 | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(240, \$_.Line.Length)) } }
  'stills: ' + @(Get-ChildItem \"\$out\\ui\\*\" -Include *.png,*.jpg -ErrorAction SilentlyContinue).Count
  exit 0
" | tee "$out/run_$era.txt"
