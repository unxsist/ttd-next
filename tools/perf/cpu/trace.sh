#!/usr/bin/env bash
# What each thread spent its time on, from an Unreal Insights trace of a tools/perf/cpu/run.sh --trace run: Insights on
# the build PC (headless) writes its timer statistics (count, inclusive and exclusive time per timer) for the game thread and
# the render thread; here the biggest are listed per frame. Small files: the per-event export of a long trace is GBs.
#   tools/perf/cpu/trace.sh <label> [threads=GameThread,RenderThread] [top=30]
set -uo pipefail
cd "$(dirname "$0")/../../.."
label="${1:?label}"; threads="${2:-GameThread,RenderThread}"; top="${3:-30}"
win="C:\\ttd\\captures-perf\\$label"; out="art/out/perf/$label"; mkdir -p "$out"
for th in ${threads//,/ }; do
  csv="$win\\timers_$th.csv"
  tools/buildpc/brun.sh "\$e='C:\\Program Files\\Epic Games\\UE_5.8\\Engine\\Binaries\\Win64\\UnrealInsights.exe'; \$p = Start-Process \$e -ArgumentList @('-OpenTraceFile=\"$win\\trace.utrace\"', '-ExecOnAnalysisCompleteCmd=\"TimingInsights.ExportTimerStatistics $csv -threads=$th\"', '-AutoQuit', '-NoUI', '-log') -PassThru; if (-not \$p.WaitForExit(900000)) { \$p.Kill(); 'insights: timeout' }; 'csv: ' + (Get-Item '$csv' -ErrorAction SilentlyContinue).Length" 2>&1 | grep -v -i "quantum\|store now\|server may" | tail -2
  scp -q "buildpc:${csv//\\//}" "$out/timers_$th.csv" 2>/dev/null || { echo "no csv for $th"; continue; }
done
python3 - "$out" "$top" <<'PY'
import csv, glob, os, sys
folder, top = sys.argv[1], int(sys.argv[2])
frames = None
for f in sorted(glob.glob(os.path.join(folder, 'timers_*.csv'))):
    rows = list(csv.DictReader(open(f, newline='', encoding='utf-8', errors='replace')))
    if not rows: continue
    keys = rows[0].keys()
    k_name = next(k for k in keys if k.lower() in ('name', 'timer', 'timername'))
    k_count = next((k for k in keys if k.lower() == 'count'), None)
    k_incl = next((k for k in keys if 'incl' in k.lower() and 'total' in k.lower()), None)
    k_excl = next((k for k in keys if 'excl' in k.lower() and 'total' in k.lower()), None)
    num = lambda r, k: float(r[k]) if k and r.get(k) not in (None, '') else 0.0
    # the frame count: the engine's own per-frame timer on that thread
    fr = [num(r, k_count) for r in rows if r[k_name] in ('FEngineLoop::Tick', 'FrameRenderFinish', 'RenderingThread Frame', 'FRenderingThread::Run', 'Frame')]
    n = max([x for x in fr if x > 0] or [1])
    print(f'\n== {os.path.basename(f)}: per frame over {n:.0f} frames (exclusive ms, inclusive ms, calls per frame)')
    rows.sort(key=lambda r: -num(r, k_excl))
    for r in rows[:top]:
        print(f'  {num(r, k_excl) * 1000 / n:8.2f} {num(r, k_incl) * 1000 / n:8.2f} {num(r, k_count) / n:8.1f}  {r[k_name][:90]}')
PY
