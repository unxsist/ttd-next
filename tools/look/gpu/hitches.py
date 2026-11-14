# Slow frames of an Unreal CSV profile and what filled them: FrameTime, GameThreadTime, RenderThreadTime, GPUTime
# and the largest exclusive stats of each thread on that frame.
import csv, sys, collections
csv.field_size_limit(1 << 30)
rows = list(csv.reader(open(sys.argv[1], newline='')))
ends = [i for i, r in enumerate(rows) if r and r[0] == 'EVENTS']
end = ends[-1] if len(ends) > 1 else len(rows)
head = rows[ends[-1]] if len(ends) > 1 else rows[0]
data = [r for r in rows[1:end] if r and r[0] != 'EVENTS' and not r[0].startswith('[')]
thr = float(sys.argv[2]) if len(sys.argv) > 2 else 100.0
skip = int(sys.argv[3]) if len(sys.argv) > 3 else 30          # the first frames are the load
idx = {h: i for i, h in enumerate(head)}
def v(r, h):
    i = idx.get(h)
    if i is None or i >= len(r) or r[i] == '': return 0.0
    try: return float(r[i])
    except ValueError: return 0.0
ft = [v(r, 'FrameTime') for r in data]
n = len(data); s = sorted(ft[skip:])
print(f'{n} frames; FrameTime p50 {s[len(s)//2]:.1f} p99 {s[int(len(s)*0.99)]:.1f} p999 {s[int(len(s)*0.999)]:.1f} max {s[-1]:.1f}; over 100 ms {sum(1 for x in ft[skip:] if x > 100)}, over 250 ms {sum(1 for x in ft[skip:] if x > 250)}, over 1000 ms {sum(1 for x in ft[skip:] if x > 1000)}')
excl = [h for h in head if h.startswith('Exclusive/')]
tally = collections.Counter()
slow = [i for i in range(skip, n) if ft[i] > thr]
for i in slow:
    r = data[i]
    parts = sorted(((v(r, h), h) for h in excl), reverse=True)[:5]
    for val, h in parts[:2]: tally[h] += 1
    if len(sys.argv) <= 4 or ft[i] > float(sys.argv[4]):
        print(f'frame {i} ({sum(ft[:i])/1000:.0f} s): frame {ft[i]:.0f} game {v(r,"GameThreadTime"):.0f} render {v(r,"RenderThreadTime"):.0f} gpu {v(r,"GPUTime"):.0f} rhi {v(r,"RHIThreadTime"):.0f} | ' + ', '.join(f'{h[10:]} {val:.0f}' for val, h in parts) + (f' | {r[0][:80]}' if r[0] else ''))
print('most frequent top stats on slow frames:')
for h, c in tally.most_common(12): print(f'  {c:4d}  {h}')
