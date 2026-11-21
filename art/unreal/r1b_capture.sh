#!/usr/bin/env bash
# Step 1b art review in the TilesLab (art helper): places the review layout and captures it in the game's light from
# the game camera (art/unreal/r1b_review.py), in the full editor on the build PC, inside the build PC's game slot.
#   art/unreal/r1b_capture.sh            (TILES_LAB, default r1b-art; R1B_WARM seconds of warm-up, default 150)
# Needs the lab's import first: TILES_LAB=r1b-art tools/buildpc/tiles-ue.sh art/unreal/tiles_assets.py --masters st_ depot_ veh_ track_
# Stills land in art/out/r1b-art/ue/.
set -euo pipefail
cd "$(dirname "$0")/../.."
lab="C:/ttd/lab/${TILES_LAB:-r1b-art}"
uproject="$lab/TilesLab/TilesLab.uproject"
filter() { grep -v -i "post-quantum\|store now\|server may need\|CLIXML" || true; }
tar -czf - --exclude='*.pyc' --exclude=__pycache__ art/unreal | ssh -o ConnectTimeout=10 buildpc "tar -xzf - -C $lab" 2>&1 | filter
scp -q game/Content/Data/tune.txt "buildpc:$lab/art/unreal/tune_game.txt"
export UE_BEAST_DIR="$lab" UE_SLOT_LABEL="${UE_SLOT_LABEL:-r1b-art}"
source tools/buildpc/ue-common.sh
ue_slot game $$ "r1b_capture.sh in ${lab##*/}" || { echo "no the build PC game slot"; exit 1; }
enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'
Remove-Item -Recurse -Force '$lab/captures' -ErrorAction SilentlyContinue
\$env:R1B_WARM = '${R1B_WARM:-150}'
\$a = @('\"$uproject\"', '-ExecutePythonScript=\"$lab/art/unreal/r1b_review.py\"', '-RenderOffscreen', '-unattended', '-nosplash', '-nopause', '-nosound', '-log', '-abslog=$lab/r1b_capture.log', '-ResX=3440', '-ResY=1440')
\$p = Start-Process 'C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealEditor.exe' -ArgumentList \$a -PassThru
if (-not \$p.WaitForExit(2400000)) { \$p.Kill(); 'TIMEOUT: killed' }
'exit: ' + \$p.ExitCode
Get-Content '$lab/r1b_capture.log' | Select-String -Pattern '=== r1b|Error:|Traceback|Fatal|LogPython: Error' | Select-Object -Last 40 | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(300, \$_.Line.Length)) }
Get-ChildItem '$lab/captures' -ErrorAction SilentlyContinue | Select-Object Name, Length | Format-Table -AutoSize | Out-String -Width 200" | iconv -t UTF-16LE | base64 -w0)
ssh -o ConnectTimeout=10 -o ServerAliveInterval=30 buildpc "powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $enc" 2>&1 | filter
mkdir -p art/out/r1b-art/ue
scp -q "buildpc:$lab/captures/*" art/out/r1b-art/ue/ 2>/dev/null || echo "no captures fetched"
ls -la art/out/r1b-art/ue/
