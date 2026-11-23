#!/usr/bin/env bash
# Runs the game on the build PC with a script (the scripted player, game/Source/Waybill/Public/WbScript.h) and fetches the
# results: stills, expect.txt, perf.json, standins.txt and the log summary.
#
#   tools/game/run.sh <label> <script.txt> [--res WxH] [--packaged] [--build] [game args...]
#
#   --packaged   run the packaged build in UE_GAME_DIR (default C:/Games/Waybill; needed for honest frame times);
#                default: the uncooked project with the editor binary (no package needed)
#   --build      sync and compile first (editor target)
#   --sound      with the game's sound (runs are silent by default: -nosound); add -wbaudioquiet=40 to keep the speakers
# quiet and -wbaudiorec=<file on the build PC> to record the mix (game/Source/Waybill/Public/WbAudio.h)
# Results: art/out/game/<label>/ (not in git). The run's files stay on the build PC in C:\ttd\captures\<label>.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/../buildpc/ue-common.sh"
label="${1:?label}"; script="${2:?script}"; shift 2
resx=2560; resy=1440; packaged=0; build=0; extra=""; nosound="'-nosound', "
while [[ $# -gt 0 ]]; do
  case "$1" in
    --res) resx="${2%x*}"; resy="${2#*x}"; shift ;;
    --packaged) packaged=1 ;;
    --build) build=1 ;;
    --sound) nosound="" ;;
    *) extra="$extra $1" ;;
  esac; shift
done
[[ $build == 1 ]] && "$here/../buildpc/ue-build.sh"
out="$UE_REPO/art/out/game/$label"; rm -rf "$out"; mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
ue_ps "New-Item -ItemType Directory -Force '$remote' | Out-Null; Remove-Item -Recurse -Force '$remote/ui', '$remote/Waybill.log' -ErrorAction SilentlyContinue; exit 0" >/dev/null
scp -q "$script" "buildpc:$remote/script.txt"
# A packaged game is named first in the call, so the build PC's slot knows it for one (ue-common.sh takes the first engine or
# game name in the text; with the editor's name first a packaged run could never take the second seat: UE_SLOT_SHARE=1).
head=""; [[ $packaged == 1 ]] && head="# Waybill.exe (the packaged game)"
ue_ps "$head
  . .\\Tools\\Pc\\env.ps1
  \$out = '$remote' -replace '/', '\\'
  \$a = @('-RenderOffscreen', '-resx=$resx', '-resy=$resy', '-windowed', '-unattended', '-nosplash', $nosound'-log', \"-abslog=\$out\\Waybill.log\", \"-wbout=\$out\", \"-wbscript=\$out\\script.txt\")
  if ('$extra'.Trim()) { \$a += '$extra'.Trim().Split(' ', [StringSplitOptions]::RemoveEmptyEntries) }
  if ($packaged -eq 1) {
    . .\\Tools\\Pc\\trust.ps1
    \$exe = Get-PackagedGameExe
    \$a = @('Waybill') + \$a
  } else { & .\\Tools\\Pc\\stage-data.ps1 | Out-Null; \$exe = \"\$UERoot\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe\"; \$a = @(\"\`\"\$Uproject\`\"\", '-game') + \$a }
  \$t = Get-Date
  \$p = Start-Process \$exe -ArgumentList \$a -PassThru
  if (-not \$p.WaitForExit(${UE_RUN_TIMEOUT_S:-1200} * 1000)) { \$p.Kill(); 'TIMEOUT: killed' }
  'run: ' + [int]((Get-Date) - \$t).TotalSeconds + ' s, exit ' + \$p.ExitCode
  if (Test-Path \"\$out\\Waybill.log\") { Get-Content \"\$out\\Waybill.log\" | Select-String -Pattern 'LogWb|Error:|Fatal|Ensure|Assertion|appError|Failed to compile' | Where-Object { \$_.Line -notmatch 'LogPakFile|LogStreaming|LogAudio' } | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(300, \$_.Line.Length)) } | Select-Object -Last 80 | Out-File -Encoding utf8 \"\$out\\summary.txt\" }
  exit 0
" | tee "$out/run.txt"
scp -q "buildpc:$remote/ui/*" "$out/" 2>/dev/null || true
scp -q "buildpc:$remote/summary.txt" "$out/summary.txt" 2>/dev/null || true
[[ -f "$out/summary.txt" ]] && sed 's/^\[[^]]*\]\[[ 0-9]*\]//' "$out/summary.txt" | cut -c1-220 | tail -40
[[ -f "$out/expect.txt" ]] && { echo "--- expect"; cat "$out/expect.txt"; }
ls "$out"
