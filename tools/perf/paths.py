#!/usr/bin/env python3
"""The performance gate's camera paths, as one director shot list (perf-gpu, quality pass).

    python3 tools/perf/paths.py <targets.json> <out.txt> [paths]

targets.json (written beside each save by perf-cpu's makers, tools/perf/saves/):
    {"map_m": 32768, "city": [x_m, y_m], "train": 1, "plane": 1}
city in metres (tile * 8 + 4). "train" is the railway's train number (1-based) or 0/absent for none; "plane" the aircraft to follow (1 = the first in the
views) or 0/absent.

paths: comma list from close,default,out,pan,zoom,train,plane (default: all that the targets allow).
Every path starts with a 3 s settle shot (named settle_*) that the reports leave out, so a cut to a new place
(streaming, the surface cache, the upscaler's history) is not counted in the path that follows; it is counted in
the run's whole-run numbers, as a player's jump would be.
Each measured shot is named <path>_<n>; the reports group by the part before the first underscore.
"""
import json, math, random, sys

SECONDS = 20.0


def main():
    t = json.load(open(sys.argv[1]))
    out = sys.argv[2]
    want = sys.argv[3].split(',') if len(sys.argv) > 3 and sys.argv[3] else None
    random.seed(11)
    size = float(t.get('map_m', 32768))
    far = min(20000.0, max(2300.0, 2300.0 * size / 4096.0))   # WbCamera.cpp: the furthest zoom on this map
    cx, cy = t['city']
    mid = (size / 2, size / 2)
    lines = ['# The performance gate camera paths (tools/perf/paths.py). Generated; do not edit.',
             f'# targets: {json.dumps(t)}']

    def shot(name, dur, look, dist, bearing, pitch, extra=''):
        (ax, ay), (bx, by) = look
        lines.append(f'shot {name} dur={dur:.2f} look={ax:.0f},{ay:.0f}>{bx:.0f},{by:.0f} dist={dist[0]:.0f}>{dist[1]:.0f} '
                     f'bearing={bearing[0]:.1f}>{bearing[1]:.1f} pitch={pitch[0]:.1f}>{pitch[1]:.1f} fov=15 {extra}'.rstrip())

    def settle(name, look, dist, bearing, pitch, extra=''):
        shot(f'settle_{name}', 3.0, (look, look), (dist, dist), (bearing, bearing), (pitch, pitch), extra)

    paths = ['close', 'default', 'out', 'pan', 'zoom'] + (['train'] if t.get('train') else []) + (['plane'] if t.get('plane') else [])
    if want:
        paths = [p for p in paths if p in want]
    for p in paths:
        if p == 'close':
            # right in on the biggest city: the closest a player plays (a street, people, cars), turning slowly
            settle(p, (cx, cy), 140, 30, 32)
            shot('close_1', SECONDS, ((cx, cy), (cx + 60, cy + 40)), (140, 120), (30, 90), (32, 30), 'ease=linear')
        elif p == 'default':
            settle(p, (cx, cy), 900, 45, 40)
            shot('default_1', SECONDS, ((cx, cy), (cx - 150, cy + 100)), (900, 900), (45, 75), (40, 40), 'ease=linear')
        elif p == 'out':
            # all the way out over the middle of the map
            settle(p, mid, far, 45, 55)
            shot('out_1', SECONDS, (mid, (mid[0] + 800, mid[1] + 500)), (far, far), (45, 60), (55, 55), 'ease=linear')
        elif p == 'pan':
            # panning fast at the default height: about 600 m a second, zigzag across the city and out into the country
            settle(p, (cx, cy), 900, 45, 40)
            x, y, b = cx, cy, 45.0
            n = int(SECONDS / 2)
            for i in range(n):
                ang = math.radians(random.uniform(0, 360))
                nx = min(max(x + 1200 * math.cos(ang), 1000), size - 1000)
                ny = min(max(y + 1200 * math.sin(ang), 1000), size - 1000)
                shot(f'pan_{i + 1}', 2.0, ((x, y), (nx, ny)), (900, 900), (b, b + 6), (40, 40), 'ease=linear cut=0')
                x, y, b = nx, ny, b + 6
        elif p == 'zoom':
            # scrolling in and out over the city: close to the furthest zoom and back, 2.5 s each way
            settle(p, (cx, cy), 120, 45, 35)
            n = int(SECONDS / 5)
            for i in range(n):
                shot(f'zoom_{2 * i + 1}', 2.5, ((cx, cy), (cx, cy)), (120, far), (45, 50), (35, 55), 'ease=inout cut=0')
                shot(f'zoom_{2 * i + 2}', 2.5, ((cx, cy), (cx, cy)), (far, 120), (50, 45), (55, 35), 'ease=inout cut=0')
        elif p == 'plane':
            # following an aircraft (the first in the air, or the one named): FWbModes::FollowPoint
            what = 'air' + (str(int(t['plane'])) if int(t['plane']) > 1 else '')
            settle(p, (cx, cy), 600, 60, 30, f'follow={what}')
            shot('plane_1', SECONDS, ((cx, cy), (cx, cy)), (600, 600), (60, 110), (30, 30), f'follow={what} ease=linear')
        elif p == 'train':
            settle(p, (cx, cy), 250, 60, 30, f'follow={int(t["train"])}')
            shot('train_1', SECONDS, ((cx, cy), (cx, cy)), (250, 250), (60, 100), (30, 30), f'follow={int(t["train"])} ease=linear')
    open(out, 'w').write('\n'.join(lines) + '\n')
    total = sum(float(l.split('dur=')[1].split()[0]) for l in lines if l.startswith('shot '))
    print(f'{out}: paths {",".join(paths)}; {total:.0f} s')


if __name__ == '__main__':
    main()
