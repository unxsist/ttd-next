#!/usr/bin/env python3
"""The costliest GPU events of each ProfileGPU dump in a game log (tools/perf/gate.sh --profilegpu).

    python3 tools/perf/profilegpu.py Waybill.log [top N] [event filter, '|'-separated] [dump number]

Unreal 5.8 prints the dump as a table ("┃ excl ┃ incl ┃ name", the name indented by depth). This prints per dump the
frame's passes (inclusive ms) and, under each pass whose name matches the filter (default: BasePass and ShadowDepths),
its N costliest leaf events by exclusive time with their draws and triangles: with r.EmitMeshDrawEvents 1 a leaf is a
mesh draw, named by its material and mesh.
"""
import re, sys


def ms(field):
    m = re.search(r'([\d.]+)\s*ms', field)
    return float(m.group(1)) if m else 0.0


def ints(block):
    cells = [c.strip() for c in block.split('│')]
    out = []
    for c in cells[:4]:
        try: out.append(int(c))
        except ValueError: out.append(0)
    return out


def read(path):
    dumps, cur = [], None
    for raw in open(path, encoding='utf-8', errors='replace'):
        if 'GPU Profile for Frame' in raw:
            cur = []; dumps.append(cur); continue
        if cur is None or '┃' not in raw:
            continue
        parts = raw.rstrip('\n').split('┃')
        if len(parts) < 4:
            continue
        excl, incl, name = parts[1], parts[2], parts[3]
        if 'ms' not in incl:
            continue
        depth = len(name) - len(name.lstrip(' '))
        d, _, p, v = ints(incl)
        cur.append(dict(depth=depth, name=name.strip(), excl=ms(excl), incl=ms(incl), draws=d, prims=p))
    return [d for d in dumps if d]


def main():
    path = sys.argv[1]
    top = int(sys.argv[2]) if len(sys.argv) > 2 else 12
    filt = [f.lower() for f in (sys.argv[3] if len(sys.argv) > 3 else 'basepass|shadowdepths').split('|')]
    which = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    dumps = read(path)
    print(f'{len(dumps)} dumps in {path}')
    for k, d in enumerate(dumps):
        if which and k + 1 != which:
            continue
        root = next((e for e in d if e['name'].startswith('Frame ')), d[0])
        print(f'\ndump {k + 1}: frame {root["incl"]:.2f} ms, {root["draws"]} draws, {root["prims"] / 1e6:.1f} M triangles')
        # the passes: children of RenderGraphExecute (the scene's render graph)
        rg = next((i for i, e in enumerate(d) if e['name'] == 'Scene'), None)
        if rg is None:
            rg = next((i for i, e in enumerate(d) if e['name'].startswith('RenderGraphExecute')), None)
        if rg is None:
            continue
        lvl = None
        passes = []
        for i in range(rg + 1, len(d)):
            if d[i]['depth'] <= d[rg]['depth']: break
            if lvl is None: lvl = d[i]['depth']
            if d[i]['depth'] == lvl: passes.append(i)
        for i in sorted(passes, key=lambda i: -d[i]['incl'])[:16]:
            e = d[i]
            print(f'  {e["incl"]:7.3f} ms  {e["draws"]:5d} draws {e["prims"] / 1e6:6.2f} M tris  {e["name"][:70]}')
        for i in passes:
            e = d[i]
            if not any(f in e['name'].lower().replace(' ', '') for f in filt):
                continue
            kids = []
            for j in range(i + 1, len(d)):
                if d[j]['depth'] <= e['depth']: break
                kids.append(d[j])
            kids.sort(key=lambda x: -x['excl'])
            print(f'  -- {e["name"][:60]} ({e["incl"]:.2f} ms): the {top} costliest events')
            for x in kids[:top]:
                print(f'       {x["excl"]:6.3f} ms  {x["draws"]:4d} draws {x["prims"] / 1e3:8.0f} k tris  {x["name"][:90]}')


if __name__ == '__main__':
    main()
