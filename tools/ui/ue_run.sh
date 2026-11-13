#!/usr/bin/env bash
# Runs the game on the build PC with an interface script (review captures, measurements) and fetches the results.
#
#   tools/ui/ue_run.sh <label> <script.txt> [--res WxH] [--packaged] [--build] [--world] [game args...]
#
#   --build      sync and compile first (editor target; with --packaged also package)
#   --packaged   run the packaged build (needed for honest frame times); default is the uncooked project
#   --world      also fetch nothing extra, but leave the 3D world on (default: -wbnoworld is NOT passed either
#                way; a script hides the world itself with "bg flat")
# Results: art/out/ui/ue/<label>/ (PNG captures, perf.json, probe_h*.json, the log summary). Not in git.
# The script language is in game/Source/Waybill/Private/Ui/WbUiSubsystem.cpp (RunCommand).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
source "$here/ue-env.sh"
source "$here/../buildpc/ue-common.sh"
label="${1:?label}"; script="${2:?script}"; shift 2
resx=2560; resy=1440; packaged=0; build=0; extra=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --res) resx="${2%x*}"; resy="${2#*x}"; shift ;;
    --packaged) packaged=1 ;;
    --build) build=1 ;;
    --world) ;;
    *) extra="$extra $1" ;;
  esac; shift
done
if [[ $build == 1 ]]; then
  "$here/../buildpc/ue-build.sh"
  [[ $packaged == 1 ]] && "$here/../buildpc/ue-package.sh" --no-sync
fi
out="$UE_REPO/art/out/ui/ue/$label"; rm -rf "$out"; mkdir -p "$out"
remote="$UE_CAPTURE_DIR/$label"
ue_ps "New-Item -ItemType Directory -Force '$remote' | Out-Null; Remove-Item -Recurse -Force '$remote/ui' -ErrorAction SilentlyContinue; exit 0" >/dev/null
scp -q "$script" "buildpc:$remote/script.txt"
ue_ps "
  . .\\Tools\\Pc\\env.ps1
  \$out = '$remote' -replace '/', '\\'
  \$a = @('-RenderOffscreen', '-resx=$resx', '-resy=$resy', '-windowed', '-unattended', '-nosplash', '-nosound', '-log', \"-abslog=\$out\\Waybill.log\", \"-wbout=\$out\", \"-wbuiscript=\$out\\script.txt\")
  if ('$extra'.Trim()) { \$a += '$extra'.Trim().Split(' ', [StringSplitOptions]::RemoveEmptyEntries) }
  if ($packaged -eq 1) { \$exe = Join-Path \$GameDir 'Windows\\Waybill.exe' }
  else { & .\\Tools\\Pc\\stage-data.ps1 | Out-Null; \$exe = \"\$UERoot\\Engine\\Binaries\\Win64\\UnrealEditor-Cmd.exe\"; \$a = @(\"\`\"\$Uproject\`\"\", '-game') + \$a }
  \$t = Get-Date
  \$p = Start-Process \$exe -ArgumentList \$a -PassThru
  if (-not \$p.WaitForExit(900000)) { \$p.Kill(); 'TIMEOUT: killed' }
  'run: ' + [int]((Get-Date) - \$t).TotalSeconds + ' s, exit ' + \$p.ExitCode
  if (Test-Path \"\$out\\Waybill.log\") { Get-Content \"\$out\\Waybill.log\" | Select-String -Pattern 'LogWb|Error:|Fatal|Ensure|Assertion|appError' | Where-Object { \$_.Line -notmatch 'LogPakFile|LogStreaming|LogAudio' } | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(300, \$_.Line.Length)) } | Select-Object -Last 60 | Out-File -Encoding utf8 \"\$out\\summary.txt\" }
  exit 0
" | tee "$out/run.txt"
scp -q "buildpc:$remote/ui/*" "$out/" 2>/dev/null || true
scp -q "buildpc:$remote/summary.txt" "$out/summary.txt" 2>/dev/null || true
[[ -f "$out/summary.txt" ]] && sed 's/^\[[^]]*\]\[[ 0-9]*\]//' "$out/summary.txt" | cut -c1-220 | tail -30
ls "$out"
