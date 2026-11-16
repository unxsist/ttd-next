#!/usr/bin/env python3
"""The performance gate's camera paths, as one director shot list (perf-gpu, quality pass).

    python3 tools/perf/paths.py <targets.json> <out.txt> [paths] [--ab variants.txt] [--seconds N]

targets.json (written beside each save by perf-cpu's makers, tools/perf/saves/):
    {"map_m": 32768, "city": [x_m, y_m], "train": 1, "plane": 1}
city in metres (tile * 8 + 4). "train" is the railway's train number (1-based) or 0/absent for none; "plane" the aircraft to
follow (1 = the first in the views) or 0/absent.

paths: comma list from close,default,out,pan,zoom,platform,street,train,plane (default: all that the targets allow).
Every path starts with a 3 s settle shot (named settle_*) that the reports leave out, so a cut to a new place
(streaming, the surface cache, the upscaler's history) is not counted in the path that follows; it is counted in
the run's whole-run numbers, as a player's jump would be.
Each measured shot is named <path>_<n>; the reports group by the part before the first underscore.

--profilegpu: a ProfileGPU dump with mesh draw events in the game's log, 4.5 s into each path's first shot.
--stills: no settle shots (the director's shots mode settles each still itself).
--ab variants.txt: an A/B run in one load. Each line "name: cvar=value cvar=value ..." is a variant; the first line is the
base and must name every cvar the others change. Each variant sets its cvars (console commands at its first settle shot)
and flies the paths (default close,default,out at --seconds, default 12); its shots are named <variant>-<path>_<n>.
Needs a build with the console (Development).
"""
import json, math, random, sys

SECONDS = 20.0


def main():
    args = sys.argv[1:]
    ab, seconds = None, None
    stills = '--stills' in args
    if stills: args.remove('--stills')
    profgpu = '--profilegpu' in args          # a ProfileGPU dump (with mesh draw events) in the log, 5 s into each path
    if profgpu: args.remove('--profilegpu')
    if '--ab' in args:
        i = args.index('--ab'); ab = args[i + 1]; del args[i:i + 2]
    if '--seconds' in args:
        i = args.index('--seconds'); seconds = float(args[i + 1]); del args[i:i + 2]
    t = json.load(open(args[0]))
    out = args[1]
    want = args[2].split(',') if len(args) > 2 and args[2] else None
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

    def settle(name, look, dist, bearing, pitch, extra='', cmds=()):
        # stills (--stills): no settle shot; the commands go before the path's first shot, at its start
        if not stills:
            shot(f'settle_{name}', 3.0, (look, look), (dist, dist), (bearing, bearing), (pitch, pitch), extra)
        pending.extend(cmds)

    pending = []
    _shot = shot
    def shot(*a, **k):
        _shot(*a, **k)
        while pending:
            lines.append(f'at 0.0 cmd {pending.pop(0)}')
        if profgpu and not a[0].startswith('settle_') and a[0].endswith('_1') and a[1] >= 6:
            lines.extend(['at 4.0 cmd r.EmitMeshDrawEvents 1', 'at 4.5 cmd ProfileGPU', 'at 5.5 cmd r.EmitMeshDrawEvents 0'])

    def path(p, pre='', S=SECONDS, cmds=()):
        n = lambda k: f'{pre}{p}_{k}'
        sp = f'{pre}{p}'
        if p == 'close':
            # right in on the biggest city: the closest a player plays (a street, people, cars), turning slowly
            settle(sp, (cx, cy), 140, 30, 32, cmds=cmds)
            shot(n(1), S, ((cx, cy), (cx + 60, cy + 40)), (140, 120), (30, 90), (32, 30), 'ease=linear')
        elif p == 'default':
            settle(sp, (cx, cy), 900, 45, 40, cmds=cmds)
            shot(n(1), S, ((cx, cy), (cx - 150, cy + 100)), (900, 900), (45, 75), (40, 40), 'ease=linear')
        elif p == 'out':
            # all the way out over the middle of the map
            settle(sp, mid, far, 45, 55, cmds=cmds)
            shot(n(1), S, (mid, (mid[0] + 800, mid[1] + 500)), (far, far), (45, 60), (55, 55), 'ease=linear')
        elif p == 'pan':
            # panning fast at the default height: about 600 m a second, zigzag across the city and out into the country
            settle(sp, (cx, cy), 900, 45, 40, cmds=cmds)
            x, y, b = cx, cy, 45.0
            for i in range(int(S / 2)):
                ang = math.radians(random.uniform(0, 360))
                nx = min(max(x + 1200 * math.cos(ang), 1000), size - 1000)
                ny = min(max(y + 1200 * math.sin(ang), 1000), size - 1000)
                shot(n(i + 1), 2.0, ((x, y), (nx, ny)), (900, 900), (b, b + 6), (40, 40), 'ease=linear cut=0')
                x, y, b = nx, ny, b + 6
        elif p == 'zoom':
            # scrolling in and out over the city: close to the furthest zoom and back, 2.5 s each way
            settle(sp, (cx, cy), 120, 45, 35, cmds=cmds)
            for i in range(int(S / 5)):
                shot(n(2 * i + 1), 2.5, ((cx, cy), (cx, cy)), (120, far), (45, 50), (35, 55), 'ease=inout cut=0')
                shot(n(2 * i + 2), 2.5, ((cx, cy), (cx, cy)), (far, 120), (50, 45), (55, 35), 'ease=inout cut=0')
        elif p in ('platform', 'street'):
            # the crowds: the busiest station's platforms, the biggest town's main street, close (people, vehicles)
            px, py = t[p]
            settle(sp, (px, py), 110, 40, 30, cmds=cmds)
            shot(n(1), S, ((px, py), (px + 30, py + 20)), (110, 100), (40, 80), (30, 28), 'ease=linear')
        elif p == 'plane':
            # following an aircraft (the first in the air, or the one named): FWbModes::FollowPoint
            what = 'air' + (str(int(t['plane'])) if int(t['plane']) > 1 else '')
            settle(sp, (cx, cy), 600, 60, 30, f'follow={what}', cmds=cmds)
            shot(n(1), S, ((cx, cy), (cx, cy)), (600, 600), (60, 110), (30, 30), f'follow={what} ease=linear')
        elif p == 'train':
            settle(sp, (cx, cy), 250, 60, 30, f'follow={int(t["train"])}', cmds=cmds)
            shot(n(1), S, ((cx, cy), (cx, cy)), (250, 250), (60, 100), (30, 30), f'follow={int(t["train"])} ease=linear')

    allowed = (['close', 'default', 'out', 'pan', 'zoom'] + [k for k in ('platform', 'street') if t.get(k)]
               + (['train'] if t.get('train') else []) + (['plane'] if t.get('plane') else []))
    if ab:
        variants = []
        for l in open(ab):
            l = l.split('#')[0].strip()
            if ':' in l:
                name, rest = l.split(':', 1)
                variants.append((name.strip(), dict(kv.split('=', 1) for kv in rest.split())))
        base = variants[0][1]
        paths = [p for p in (want or ['close', 'default', 'out']) if p in allowed]
        for name, cv in variants:
            full = dict(base); full.update(cv)
            cmds = [f'{k.replace("~", " ")} {v}' for k, v in full.items()]   # a '~' in a name is a space (wb.Set~ground.lod=1)
            for k, p in enumerate(paths):
                path(p, f'{name}-', seconds or 12.0, cmds if k == 0 else ())
        paths = [f'{v[0]}:{",".join(paths)}' for v in variants]
    else:
        paths = [p for p in allowed if not want or p in want]
        for p in paths:
            path(p, '', seconds or SECONDS)
    open(out, 'w').write('\n'.join(lines) + '\n')
    total = sum(float(l.split('dur=')[1].split()[0]) for l in lines if l.startswith('shot '))
    print(f'{out}: paths {" ".join(paths)}; {total:.0f} s')


if __name__ == '__main__':
    main()
