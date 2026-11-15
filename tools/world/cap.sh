#!/usr/bin/env bash
# One measured game on the build PC: a packaged build with an interface script, its memory sampled every 2 s, optionally
# under a job-object cap. Waits for and holds the build PC's Unreal slot (tools/buildpc/ue-slot.sh).
#   tools/mem/run.sh <label> <script.txt> [--game C:/Games/WaybillTest] [--res 1920x1080] [--commit-cap GB] [--ws-cap GB] [game args...]
# Results in art/out/mem/<label>/: mem.csv, summary.txt, run.txt, stills, perf.json, memreports.
set -uo pipefail
cd "$(dirname "$0")/../.."
label="${1:?label}"; script="${2:?script}"; shift 2
game="C:/Games/WaybillTest"; res=1920x1080; ccap=0; wcap=0; extra=""; exe="Windows\\Waybill\\Binaries\\Win64\\Waybill.exe"
while [[ $# -gt 0 ]]; do
  case "$1" in
    --game) game="$2"; shift ;; --res) res="$2"; shift ;; --exe) exe="$2"; shift ;;
    --commit-cap) ccap="$2"; shift ;; --ws-cap) wcap="$2"; shift ;;
    *) extra="$extra $1" ;;
  esac; shift
done
ssh_() { ssh -o ConnectTimeout=10 -o ServerAliveInterval=30 buildpc "$@"; }
ps_() { local enc; enc=$(printf '%s' "\$ProgressPreference='SilentlyContinue'; $1" | iconv -t UTF-16LE | base64 -w0); ssh_ "powershell -NoProfile -ExecutionPolicy Bypass -EncodedCommand $enc" 2>&1 | grep -v -i "post-quantum\|store now\|server may need\|CLIXML\|Objs Version"; }
remote="C:/ttd/captures-world/$label"; rwin="${remote//\//\\}"; gwin="${game//\//\\}"
out="art/out/world/$label"; rm -rf "$out"; mkdir -p "$out"
# the build PC's Unreal slot (the working notes section 0): wait for it and hold it while this script runs.
export UE_SLOT_LABEL="${UE_SLOT_LABEL:-engine-b}"
tools/buildpc/ue-slot.sh ensure --slot game --label "$UE_SLOT_LABEL" --pid $$ --why "tools/mem/run.sh $label" --dirs "C:/dev/ttd-next-ground;$game" || { echo "no the build PC slot: not started"; exit 1; }
ps_ "New-Item -ItemType Directory -Force '$rwin' | Out-Null; Remove-Item -Recurse -Force '$rwin\\*' -ErrorAction SilentlyContinue; Remove-Item -Recurse -Force '$gwin\\Windows\\Waybill\\Saved\\Profiling\\MemReports','$gwin\\Windows\\Waybill\\Saved\\Profiling\\LLM' -ErrorAction SilentlyContinue; exit 0" >/dev/null
scp -q "$script" "buildpc:$remote/script.txt"; scp -q tools/mem/mem_watch.ps1 tools/mem/launch.ps1 "buildpc:$remote/"
( ssh_ "powershell -NoProfile -ExecutionPolicy Bypass -File $rwin\\mem_watch.ps1 -Seconds 2400 -Match $(basename "$game") -Out $rwin\\mem.csv" >/dev/null 2>&1 & )
ps_ "& '$rwin\\launch.ps1' -Exe '$gwin\\$exe' -Out '$rwin' -Script '$rwin\\script.txt' -Res $res -CommitCapGB $ccap -WsCapGB $wcap -Extra '$extra'
  if (Test-Path '$rwin\\Waybill.log') { Get-Content '$rwin\\Waybill.log' | Select-String -Pattern 'LogWb|Error:|Fatal|Ensure|Assertion|appError|OutOfMemory|Out of memory|memory' | ForEach-Object { \$_.Line.Substring(0, [Math]::Min(300, \$_.Line.Length)) } | Select-Object -Last 80 | Out-File -Encoding utf8 '$rwin\\summary.txt' }
  \$mr = '$gwin\\Windows\\Waybill\\Saved\\Profiling\\MemReports'; if (Test-Path \$mr) { New-Item -ItemType Directory -Force '$rwin\\memreports' | Out-Null; Get-ChildItem \$mr -Recurse -File | Copy-Item -Destination '$rwin\\memreports'; Remove-Item -Recurse -Force \$mr }
  \$ll = '$gwin\\Windows\\Waybill\\Saved\\Profiling\\LLM'; if (Test-Path \$ll) { New-Item -ItemType Directory -Force '$rwin\\llm' | Out-Null; Get-ChildItem \$ll -Recurse -File | Copy-Item -Destination '$rwin\\llm'; Remove-Item -Recurse -Force \$ll }
  Start-Sleep 12; exit 0" | tee "$out/run.txt"
scp -q -r "buildpc:$remote/ui/*" "$out/" 2>/dev/null
scp -q "buildpc:$remote/summary.txt" "buildpc:$remote/mem.csv" "buildpc:$remote/Waybill.log" "$out/" 2>/dev/null
scp -q -r "buildpc:$remote/memreports" "$out/" 2>/dev/null
scp -q -r "buildpc:$remote/llm" "$out/" 2>/dev/null
python3 - "$out/mem.csv" <<'PY'
import csv,sys
try: rows=list(csv.DictReader(open(sys.argv[1])))
except Exception: rows=[]
if rows:
  m=lambda k: max(int(r[k]) for r in rows)
  print(f"peaks: working set {m('ws_mb')} MB, private commit {m('private_mb')} MB, video dedicated {m('gpu_ded_mb')} MB, shared {m('gpu_shared_mb')} MB, card {m('card_ded_mb')} MB ({len(rows)} samples)")
PY
ls "$out"
