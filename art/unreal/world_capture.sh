#!/usr/bin/env bash
# World scenery art review in the TilesLab (art helper): places the review layout and captures it in the game's light from
# the game camera (art/unreal/world_review.py), in the full editor on the build PC, inside the build PC's game slot.
#   art/unreal/world_capture.sh            (TILES_LAB, default world-art; R1B_WARM seconds of warm-up, default 150)
# WORLD_IMPORT=1 runs the lab's import first in the same slot ticket; otherwise it needs the import first: TILES_LAB=world-art tools/buildpc/tiles-ue.sh art/unreal/tiles_assets.py --masters tw_ rd_ sc_ rv_ track_
# Stills land in art/out/world-art/ue/.
set -euo pipefail
cd "$(dirname "$0")/../.."
lab="C:/ttd/lab/${TILES_LAB:-world-art}"
uproject="$lab/TilesLab/TilesLab.uproject"
filter() { grep -v -i "post-quantum\|store now\|server may need\|CLIXML" || true; }
tar -czf - --exclude='*.pyc' --exclude=__pycache__ --exclude=ref_target.png art/unreal art/2d/tiles | ssh -o ConnectTimeout=10 buildpc "tar -xzf - -C $lab" 2>&1 | filter
scp -q game/Content/Data/tune.txt "buildpc:$lab/art/unreal/tune_game.txt"
export UE_BEAST_DIR="$lab" UE_SLOT_LABEL="${UE_SLOT_LABEL:-world-art}"
source tools/buildpc/ue-common.sh
ue_slot game $$ "world_capture.sh in ${lab##*/}" || { echo "no the build PC game slot"; exit 1; }
enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'
Remove-Item -Recurse -Force '$lab/captures' -ErrorAction SilentlyContinue
if ('${WORLD_IMPORT:-0}' -eq '1') { & 'C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe' '$uproject' -run=pythonscript \"-script=$lab/art/unreal/tiles_assets.py tw_ rd_ sc_ rv_\" -unattended -nosplash -nopause -stdout -nullrhi 2>&1 | Select-String -Pattern 'TILES_IMPORT|Error:|Traceback' | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(200, \$_.Line.Length)) } }
\$env:R1B_WARM = '${R1B_WARM:-150}'
\$a = @('\"$uproject\"', '-ExecCmds=\"py $lab/art/unreal/world_review.py\"', '-RenderOffscreen', '-unattended', '-nosplash', '-nopause', '-nosound', '-log', '-abslog=$lab/world_capture.log', '-ResX=3440', '-ResY=1440')
\$p = Start-Process 'C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor.exe' -ArgumentList \$a -PassThru
if (-not \$p.WaitForExit(2400000)) { \$p.Kill(); 'TIMEOUT: killed' }
'exit: ' + \$p.ExitCode
Get-Content '$lab/world_capture.log' | Select-String -Pattern '=== world|Error:|Traceback|Fatal|LogPython: Error' | Select-Object -Last 40 | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(300, \$_.Line.Length)) }
Get-ChildItem '$lab/captures' -ErrorAction SilentlyContinue | Select-Object Name, Length | Format-Table -AutoSize | Out-String -Width 200" | iconv -t UTF-16LE | base64 -w0)
ssh -o ConnectTimeout=10 -o ServerAliveInterval=30 buildpc "powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $enc" 2>&1 | filter
mkdir -p art/out/world-art/ue
scp -q "buildpc:$lab/captures/*" art/out/world-art/ue/ 2>/dev/null || echo "no captures fetched"
ls -la art/out/world-art/ue/
