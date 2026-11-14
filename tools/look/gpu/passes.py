# Per-pass GPU time from an Unreal CSV profile (header row at the end; rows grow as stats appear).
import csv, sys
csv.field_size_limit(1 << 30)
rows = list(csv.reader(open(sys.argv[1], newline='')))
ends = [i for i, r in enumerate(rows) if r and r[0] == 'EVENTS']
end = ends[-1] if len(ends) > 1 else len(rows)
head = rows[ends[-1]] if len(ends) > 1 else rows[0]
data = [r for r in rows[1:end] if r and r[0] != 'EVENTS' and not r[0].startswith('[')]
def col(name):
    i = head.index(name); out = []
    for r in data:
        try: out.append(float(r[i]) if i < len(r) and r[i] != '' else 0.0)
        except ValueError: out.append(0.0)
    return out
n = len(data); print(n, 'frames')
gt = col('GPUTime'); ft = col('FrameTime')
s = sorted(gt); print(f'GPUTime mean {sum(gt)/n:.2f} p99 {s[int(n*0.99)]:.2f} p999 {s[int(n*0.999)]:.2f} max {s[-1]:.2f} at frame {gt.index(s[-1])}; frames over 50 ms {sum(1 for v in gt if v > 50)}, over 200 ms {sum(1 for v in gt if v > 200)}')
gpu = [h for h in head if h.startswith('GPU/')]
stats = []
for g in gpu:
    v = col(g); sv = sorted(v)
    stats.append((sv[-1], g, sum(v) / n, sv[int(n * 0.99)], v.index(sv[-1])))
top = int(sys.argv[2]) if len(sys.argv) > 2 else 16
for mx, g, mean, p99, at in sorted(stats, reverse=True)[:top]:
    print(f'{g:34s} mean {mean:6.2f}  p99 {p99:6.2f}  max {mx:8.2f} (frame {at})')
for k in ['GPUMem/LocalUsedMB', 'GPUMem/LocalBudgetMB', 'GPUMem/SystemUsedMB', 'RayTracingGeometry/TotalResidentSizeMB', 'MemoryFreeMB']:
    if k in head:
        v = col(k); print(f'{k:40s} min {min(v):8.0f} max {max(v):8.0f}')
# the worst GPU frames and what was happening (events near them)
ev = [(i, r[0]) for i, r in enumerate(data) if r[0]]
worst = sorted(range(n), key=lambda i: -gt[i])[:int(sys.argv[3]) if len(sys.argv) > 3 else 6]
for w in worst:
    near = [e for i, e in ev if abs(i - w) < 90][:3]
    parts = sorted(((col_v, g) for g in gpu for col_v in [float(data[w][head.index(g)] or 0) if head.index(g) < len(data[w]) else 0.0]), reverse=True)[:4]
    print(f'frame {w}: GPU {gt[w]:.1f} ms  ' + ', '.join(f'{g[4:]} {v:.1f}' for v, g in parts) + (f'  events: {near}' if near else ''))
