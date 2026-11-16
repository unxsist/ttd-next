#!/usr/bin/env python3
"""perf-cpu's table from a tools/perf/cpu/run.sh result folder: per view, frame / game / render / RHI / GPU (mean, p99,
max), frames over 25 ms, and every Wb/* system column (mean, p99, max), the biggest first; then the frames over 25 ms
with what filled them. Reads perf.json (the game's rows, which name the views in order) and csv/NN.csv (one per view).

    python3 tools/perf/cpu/report.py art/out/perf/<label> [--hitches N]
"""
import csv, json, os, sys, glob

csv.field_size_limit(1 << 30)


def load_csv(path):
    rows = list(csv.reader(open(path, newline='', encoding='utf-8', errors='replace')))
    ends = [i for i, r in enumerate(rows) if r and r[0] == 'EVENTS']
    head = rows[0]
    data = [r for r in rows[1:] if r and r[0] not in ('EVENTS',) and not r[0].startswith('[') and len(r) >= len(head) - 2]
    if ends and len(ends) > 1:
        head = rows[ends[-1]]
    idx = {h: i for i, h in enumerate(head)}
    def col(h):
        i = idx.get(h)
        out = []
        for r in data:
            try: out.append(float(r[i]) if i is not None and i < len(r) and r[i] != '' else 0.0)
            except ValueError: out.append(0.0)
        return out
    return head, data, col


def stats(v):
    if not v: return (0.0, 0.0, 0.0)
    s = sorted(v)
    return (sum(v) / len(v), s[min(len(s) - 1, int(len(s) * 0.99))], s[-1])


def main():
    folder = sys.argv[1]
    nh = int(sys.argv[sys.argv.index('--hitches') + 1]) if '--hitches' in sys.argv else 8
    names = []
    try:
        names = [r['name'] for r in json.load(open(os.path.join(folder, 'perf.json')))]
    except Exception:
        pass
    files = sorted(glob.glob(os.path.join(folder, 'csv', '*.csv')))
    try:   # the profiles' own names, in order (run.sh writes them; the game's rows can be several a profile)
        listed = [l.strip() for l in open(os.path.join(folder, 'views.txt')) if l.strip()]
        if listed: names = listed
    except Exception:
        pass
    print(f'{folder}: {len(files)} views')
    # The game's own rows (every build, Shipping too: it has no CSV profiler): fps, frame, game thread, GPU.
    try:
        rows = json.load(open(os.path.join(folder, 'perf.json')))
        print(f"{'view':<16} {'fps':>6} {'frame':>6} {'med':>6} {'p99':>6} {'p999':>6} {'max':>7} {'>33':>4} {'>50':>4} {'game':>6} {'game max':>8} {'gpu':>6} {'gpu p99':>7}")
        for r in rows:
            print(f"{r['name']:<16} {r['fps']:6.1f} {r['frame_ms']:6.1f} {r['frame_med_ms']:6.1f} {r['frame_p99_ms']:6.1f} {r['frame_p999_ms']:6.1f} {r['frame_max_ms']:7.1f} {r['hitches_33']:4d} {r['hitches_50']:4d} {r['game_ms']:6.1f} {r['game_max_ms']:8.1f} {r['gpu_ms']:6.1f} {r['gpu_p99_ms']:7.1f}")
    except Exception as e:
        print('no perf.json rows:', e)
    for k, f in enumerate(files):
        name = names[k] if k < len(names) else os.path.basename(f)
        head, data, col = load_csv(f)
        skip = 5  # the first frames of a profile carry the start's own cost
        ft = col('FrameTime')[skip:]
        if not ft: continue
        thr = {h: col(h)[skip:] for h in ('FrameTime', 'GameThreadTime', 'RenderThreadTime', 'RHIThreadTime', 'GPUTime')}
        over = sum(1 for x in ft if x > 25.0)
        fm = stats(ft)
        print(f'\n== {name}: {len(ft)} frames, {1000.0 / fm[0]:.1f} fps, frames over 25 ms: {over}')
        print('   ' + '  '.join(f'{h.replace("ThreadTime", "").replace("Time", "")} {m:.1f}/{p:.1f}/{x:.0f}' for h, (m, p, x) in ((h, stats(v)) for h, v in thr.items())) + '   (mean/p99/max ms)')
        wb = [h for h in head if h.startswith('Wb/')]
        rows = sorted(((stats(col(h)[skip:]), h) for h in wb), key=lambda t: -t[0][0])
        for (m, p, x), h in rows:
            if x < 0.05: continue
            print(f'   {h[3:]:<16} {m:6.2f} {p:7.2f} {x:7.1f}')
        # The slow frames: game thread and the Wb columns that filled them.
        cols = {h: col(h)[skip:] for h in wb}
        gt = thr['GameThreadTime']
        slow = sorted(range(len(ft)), key=lambda i: -ft[i])[:nh]
        for i in sorted(slow):
            if ft[i] <= 25.0: continue
            # A row's FrameTime is the frame before it (measured as the next one starts): what filled it is in row i - 1.
            j = max(i - 1, 0)
            top = sorted(((cols[h][j], h) for h in wb), reverse=True)[:4]
            print(f'   slow frame {i}: frame {ft[i]:.0f} game {gt[j]:.0f} render {thr["RenderThreadTime"][j]:.0f} gpu {thr["GPUTime"][j]:.0f} | ' + ', '.join(f'{h[3:]} {v:.0f}' for v, h in top if v >= 0.5))
    mem = os.path.join(folder, 'mem.csv')
    if os.path.exists(mem):
        try:
            rs = list(csv.DictReader(open(mem)))
            if rs:
                m = lambda k: max(int(r[k]) for r in rs)
                print(f'\nmemory peaks: working set {m("ws_mb")} MB, commit {m("private_mb")} MB, video {m("gpu_ded_mb")} MB ({len(rs)} samples)')
        except Exception as e:
            print('memory: ', e)


if __name__ == '__main__':
    main()
