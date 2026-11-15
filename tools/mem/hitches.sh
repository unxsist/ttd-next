#!/usr/bin/env bash
# The game thread's long frames from an Unreal Insights trace of a tools/mem run (-trace=cpu,frame,bookmark -tracefile=...):
# exports the GameThread's timing events with UnrealInsights.exe on the build PC (headless), then lists here what took long.
#   tools/mem/hitches.sh <C:/path/to/trace.utrace> [min_ms=80]
set -uo pipefail
cd "$(dirname "$0")/../.."
trace="${1:?trace}"; min="${2:-80}"
win="${trace//\//\\}"; csv="${win%.utrace}_gt.csv"
tools/buildpc/brun.sh "\$e='C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealInsights.exe'; \$p = Start-Process \$e -ArgumentList @('-OpenTraceFile=\"$win\"', '-ExecOnAnalysisCompleteCmd=\"TimingInsights.ExportTimingEvents $csv -columns=ThreadName,TimerName,StartTime,EndTime,Duration,Depth -threads=GameThread\"', '-AutoQuit', '-NoUI', '-log') -PassThru; if (-not \$p.WaitForExit(900000)) { \$p.Kill(); 'insights: timeout' }; 'csv: ' + (Get-Item '$csv' -ErrorAction SilentlyContinue).Length" 2>&1 | tail -3
out="art/out/mem/$(basename "${trace%.utrace}")_gt.csv"
scp -q "buildpc:${csv//\\//}" "$out" 2>/dev/null || { echo "no csv"; exit 1; }
python3 - "$out" "$min" <<'PY'
import csv, sys, collections
path, minms = sys.argv[1], float(sys.argv[2])
rows = list(csv.DictReader(open(path, newline='', encoding='utf-8', errors='replace')))
# the long top-level frames, and inside each the biggest timers a few levels down
frames = [r for r in rows if r.get('Depth') == '0' and float(r['Duration']) * 1000 >= minms]
print(f"{len(rows)} game-thread events; {len(frames)} top-level events over {minms:.0f} ms")
tot = collections.Counter(); cnt = collections.Counter()
for r in rows:
    d = int(r['Depth']); ms = float(r['Duration']) * 1000
    if 1 <= d <= 6 and ms >= minms * 0.5: tot[r['TimerName']] += ms; cnt[r['TimerName']] += 1
for name, ms in tot.most_common(25): print(f"  {ms:9.0f} ms in {cnt[name]:4d} long events  {name}")
PY
