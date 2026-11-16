#!/usr/bin/env python3
"""The gate's numbers from one scene's run (tools/perf/gate.sh): python3 report.py <run dir> <scene> [targets.json]

Frames come from PresentMon (present.csv): every frame the game handed the display, timed by Windows, so the numbers
hold in any build, Shipping too. They are split into the camera paths by the game's own per-shot frame counts
(report.json, the director's perf mode), counted back from the last measured frame. GPU time per path is the game's
(RHI GPU frame time). With a CSV profile (profile.csv, --csv) also the top GPU passes and the Wb/* game-thread columns.
"""
import csv, json, os, sys
from collections import OrderedDict

FLOOR_HZ = 48.0          # the MSI MAG341CQ's FreeSync floor: a frame longer than this blanks the screen
GATE_MS = 25.0           # the gate: no frame over 25 ms in steady play
TARGET_FPS = 60.0


def pct(v, p):
    s = sorted(v)
    return s[min(len(s) - 1, int(len(s) * p))] if s else 0.0


def stats(ft):
    if not ft:
        return None
    n = len(ft); mean = sum(ft) / n
    worst = sorted(ft)[-max(1, n // 100):]
    return dict(n=n, fps=1000.0 / mean, low1=1000.0 / (sum(worst) / len(worst)), p99=pct(ft, 0.99), worst=max(ft),
                over25=sum(1 for x in ft if x > GATE_MS), under48=sum(1 for x in ft if x > 1000.0 / FLOOR_HZ),
                under60=sum(1 for x in ft if x > 1000.0 / TARGET_FPS + 0.5))


def read_present(path):
    if not os.path.exists(path):
        return []
    rows = list(csv.DictReader(open(path, newline='')))
    if not rows:
        return []
    k = 'FrameTime' if 'FrameTime' in rows[0] else 'MsBetweenPresents'
    out = []
    for r in rows:
        try:
            out.append(float(r[k]))
        except (ValueError, KeyError, TypeError):
            pass
    return out


def main():
    d, scene = sys.argv[1], sys.argv[2]
    rep = json.load(open(os.path.join(d, 'report.json'))) if os.path.exists(os.path.join(d, 'report.json')) else {}
    ui = []
    for root, _, files in os.walk(d):
        for f in files:
            if f.startswith('perf') and f.endswith('.json') and root != d:
                try:
                    j = json.load(open(os.path.join(root, f)))
                    ui += j if isinstance(j, list) else j.get('rows', [j])
                except Exception:
                    pass
    ft = read_present(os.path.join(d, 'present.csv'))
    w, h = rep.get('width', 0), rep.get('height', 0)
    groups = OrderedDict()
    fpath = os.path.join(d, 'frames.csv')
    if os.path.exists(fpath) and rep.get('shots'):
        # the game's own per-frame log (perf mode): exact, every measured frame with its shot
        names = {int(s['index']): s['shot'] for s in rep['shots'] if 'index' in s}
        rows = list(csv.DictReader(open(fpath)))
        measured = [float(r['frame_ms']) for r in rows]
        for r in rows:
            name = names.get(int(r['shot']), 'shot' + r['shot'])
            if name.startswith('settle_'):
                continue
            G = groups.setdefault(name.split('_')[0], {'ft': [], 'gpu': 0.0, 'n': 0, 'game': [], 'pct': []})
            G['ft'].append(float(r['frame_ms'])); G['gpu'] += float(r['gpu_ms']); G['n'] += 1; G['game'].append(float(r['game_ms']))
            G['pct'].append(float(r.get('screen_pct') or 100.0))
        ft = measured
    elif rep.get('shots') and ft:
        counts = [(s['shot'], int(s['frames']), s.get('gpu_ms_avg', 0.0)) for s in rep['shots']]
        total = sum(c for _, c, _ in counts)
        tail = 2                                   # presents after the run finished (the exit)
        start = max(0, len(ft) - tail - total)
        i = start
        for name, c, g in counts:
            seg = ft[i:i + c]; i += c
            if name.startswith('settle_'):
                continue
            key = name.split('_')[0]
            G = groups.setdefault(key, {'ft': [], 'gpu': 0.0, 'n': 0})
            G['ft'] += seg[min(len(seg), 10):] if key == 'pan' or key == 'zoom' else seg   # the path's own frames
            G['gpu'] += g * c; G['n'] += c
        measured = ft[start:start + total]
    elif ui and ft:
        measured = []
        for row in ui:
            n = int(row.get('frames', 0))
            seg = ft[max(0, len(ft) - 2 - n):len(ft) - 2]
            groups[row['name'].split('_')[0]] = {'ft': seg, 'gpu': row.get('gpu_ms', 0.0) * n, 'n': n}
            measured = seg
    else:
        measured = ft
    print(f'{scene}: {w}x{h}, {len(measured)} frames measured' + ('' if ft else ' (no per-frame data: an older build, per-shot means only)'))
    hdr = f'  {"path":9s} {"fps":>6s} {"1%low":>6s} {"p99":>6s} {"worst":>7s} {">25ms":>6s} {"<48Hz":>6s} {"<60":>5s} {"GPU ms":>7s} {"game ms":>8s} {"res %":>6s}'
    print(hdr)
    def line(name, s, gpu, game=None, pct=None):
        ok = s['p99'] <= 1000.0 / TARGET_FPS and s['over25'] == 0
        g = f'{game:8.2f}' if game is not None else ' ' * 8
        p = f'{pct:6.0f}' if pct is not None else ' ' * 6
        lim = '' if game is None else ('  (limit: GPU)' if gpu > game else '  (limit: game thread)')
        print(f'  {name:9s} {s["fps"]:6.1f} {s["low1"]:6.1f} {s["p99"]:6.1f} {s["worst"]:7.1f} {s["over25"]:6d} {s["under48"]:6d} {s["under60"]:5d} {gpu:7.2f} {g} {p}  {"pass" if ok else "FAIL"}{lim if not ok else ""}')
    for k, G in groups.items():
        s = stats(G['ft'])
        if s:
            line(k, s, G['gpu'] / max(1, G['n']), sum(G['game']) / len(G['game']) if G.get('game') else None,
                 sum(G['pct']) / len(G['pct']) if G.get('pct') else None)
    if not ft and rep.get('shots'):
        # an older build: the per-shot means are all there is
        for sh in rep['shots']:
            if not sh['shot'].startswith('settle_'):
                print(f'  {sh["shot"]:9s} {sh["avg_fps"]:6.1f}  (mean only)  GPU {sh.get("gpu_ms_avg", 0):.2f} ms')
    s = stats(measured)
    if s:
        line('all', s, rep.get('gpu_ms_avg', 0.0) if rep else 0.0)
    if rep:
        print(f'  game thread {rep.get("game_ms_avg", 0):.2f} ms (p99 {rep.get("game_ms_p99", 0):.1f}, max {rep.get("game_ms_max", 0):.1f}); '
              f'render thread {rep.get("render_ms_avg", 0):.2f} (p99 {rep.get("render_ms_p99", 0):.1f}); '
              f'GPU {rep.get("gpu_ms_avg", 0):.2f} (p99 {rep.get("gpu_ms_p99", 0):.1f}, max {rep.get("gpu_ms_max", 0):.1f})')
    for row in ui:
        print(f'  ui perf {row.get("name")}: {row.get("fps", 0):.1f} fps, p99 {row.get("frame_p99_ms", 0):.1f}, worst {row.get("frame_max_ms", 0):.1f}, '
              f'game {row.get("game_ms", 0):.2f} (max {row.get("game_max_ms", 0):.1f}), GPU {row.get("gpu_ms", 0):.2f} (p99 {row.get("gpu_p99_ms", 0):.1f})')
    mem = os.path.join(d, 'mem.csv')
    if os.path.exists(mem):
        rows = list(csv.DictReader(open(mem)))
        if rows:
            m = lambda k: max(int(r[k]) for r in rows)
            print(f'  memory peaks: working set {m("ws_mb")} MB, commit {m("private_mb")} MB, video {m("gpu_ded_mb")} MB (card {m("card_ded_mb")} MB)')
    prof = os.path.join(d, 'profile.csv')
    if os.path.exists(prof):
        passes(prof)


def passes(path):
    """Per-pass GPU means from Unreal's CSV profile, and the Wb/* columns (perf-cpu's scopes)."""
    csv.field_size_limit(1 << 30)
    rows = list(csv.reader(open(path, newline='')))
    ends = [i for i, r in enumerate(rows) if r and r[0] == 'EVENTS']
    head = rows[ends[-1]] if len(ends) > 1 else rows[0]
    data = [r for r in rows[1:(ends[-1] if len(ends) > 1 else len(rows))] if r and r[0] != 'EVENTS' and not r[0].startswith('[')]
    def col(name):
        i = head.index(name); v = []
        for r in data:
            try: v.append(float(r[i]) if i < len(r) and r[i] != '' else 0.0)
            except ValueError: v.append(0.0)
        return v
    n = len(data)
    if not n:
        return
    res = []
    for g in head:
        if g.startswith('GPU/'):
            v = col(g); res.append((sum(v) / n, pct(v, 0.99), g[4:]))
    res.sort(reverse=True)
    print(f'  GPU passes (CSV profile, {n} frames; mean / p99 ms):')
    for m, p, g in res[:24]:
        if m >= 0.05:
            print(f'    {g:40s} {m:6.2f} {p:6.2f}')
    wb = [(sum(col(g)) / n, pct(col(g), 0.99), g) for g in head if g.startswith('Wb/') or g.startswith('Exclusive/GameThread/Wb')]
    if wb:
        print('  game-thread systems (mean / p99 ms):')
        for m, p, g in sorted(wb, reverse=True)[:20]:
            print(f'    {g:40s} {m:6.2f} {p:6.2f}')


if __name__ == '__main__':
    main()
