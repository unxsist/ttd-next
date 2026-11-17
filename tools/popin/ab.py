#!/usr/bin/env python3
"""popin: the A (old) and B (new) passes of a perf run side by side, per move (tools/popin/perf_*.txt).
   python3 tools/popin/ab.py game/Saved/cycles/popin-p2000/report.json"""
import json, sys
r = json.load(open(sys.argv[1]))
by = {s['shot']: s for s in r.get('shots', [])}
keys = [('frame_ms_avg', 'frame'), ('frame_ms_p99', 'p99'), ('frame_ms_max', 'worst'), ('game_ms_avg', 'game'), ('render_ms_avg', 'render'), ('gpu_ms_avg', 'gpu'), ('frames_over_25ms', '>25')]
print(f"{'move':14}" + ''.join(f"{h:>15}" for _, h in keys))
tot = {'A': [], 'B': []}
for name in [s['shot'] for s in r['shots'] if s['shot'].startswith('A_')]:
    m = name[2:]
    a, b = by.get('A_' + m), by.get('B_' + m)
    if not a or not b: continue
    if m != 'settle':
        tot['A'].append(a); tot['B'].append(b)
    print(f"{m:14}" + ''.join(f"{a[k]:7.1f}/{b[k]:<7.1f}" for k, _ in keys))
def mean(L, k): return sum(x[k] * x['frames'] for x in L) / max(1, sum(x['frames'] for x in L))
print(f"{'all (A/B)':14}" + ''.join(f"{mean(tot['A'], k):7.1f}/{mean(tot['B'], k):<7.1f}" for k, _ in keys))
