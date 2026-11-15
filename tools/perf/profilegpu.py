#!/usr/bin/env python3
"""The biggest GPU events of each ProfileGPU dump in a game log (tools/perf/gate.sh --profilegpu).

    python3 tools/perf/profilegpu.py Waybill.log [top N] [pass filter]

Unreal prints the dump as an indented tree, one event a line ("LogRHI: ... 12.3% 1.23ms Name ..."). This prints, per
dump, the top-level passes and the N costliest events under each pass that matches the filter (default: base pass,
shadow depths), so a pass's cost is split into its draws (with r.EmitMeshDrawEvents 1 every mesh draw is an event).
"""
import re, sys

LINE = re.compile(r'LogRHI:\s*(?:Display:\s*)?(\s*)([\d.]+)%\s*([\d.]+)ms\s+(.*?)\s*(?:\d+\s+draws?.*)?$')


def main():
    path = sys.argv[1]
    top = int(sys.argv[2]) if len(sys.argv) > 2 else 12
    filt = (sys.argv[3] if len(sys.argv) > 3 else 'basepass|shadowdepths').lower().split('|')
    dumps, cur = [], None
    for raw in open(path, errors='replace'):
        if 'Perf event tree' in raw or 'GPU Profile' in raw or 'Profiling the next GPU frame' in raw:
            cur = []; dumps.append(cur); continue
        m = LINE.search(raw)
        if m and cur is not None:
            cur.append((len(m.group(1)), float(m.group(3)), m.group(4)))
    if not dumps:
        print('no ProfileGPU dump in', path); return
    for k, d in enumerate(dumps):
        if not d: continue
        base = min(i for i, _, _ in d)
        print(f'dump {k + 1}: {len(d)} events')
        for idx, (ind, ms, name) in enumerate(d):
            if ind == base + 2 or ind == base:   # the frame's passes
                pass
        # top-level passes: the shallowest indent below the root
        levels = sorted(set(i for i, _, _ in d))
        lvl = levels[1] if len(levels) > 1 else levels[0]
        passes = [(ms, name, i) for i, (ind, ms, name) in enumerate(d) if ind == lvl]
        for ms, name, i in sorted(passes, reverse=True)[:14]:
            print(f'  {ms:7.2f} ms  {name}')
        for ms, name, i in passes:
            if not any(f in name.lower().replace(' ', '') for f in filt):
                continue
            kids = []
            for j in range(i + 1, len(d)):
                if d[j][0] <= lvl: break
                kids.append((d[j][1], d[j][2], d[j][0] - lvl))
            leaf = sorted(kids, reverse=True)[:top]
            print(f'  -- {name} ({ms:.2f} ms): its {top} costliest events')
            for kms, kname, depth in leaf:
                print(f'       {kms:6.2f} ms  {"  " * (depth // 2)}{kname[:100]}')


if __name__ == '__main__':
    main()
