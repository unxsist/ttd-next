#!/usr/bin/env python3
"""Checks the roster against docs/design/fleet.md (sections 1 and 6). Run from the repository root:
    python3 tools/content/fleet_check.py [--table] [--art <art/export dir>]

- the choices per decade: models (one name; its cargo rows and the cars of one unit together) and distinct
  bodies, per mode and duty (--table prints them);
- dominance: within one mode, duty and cargo, a model that is better or equal on everything (speed, power or
  capacity, price and price per unit, running cost and per unit, reliability, the waters or runways it needs) than another in the same year, while that other still has five
  years or more on sale, is an error: nobody would buy the other;
- every asset (and trailer) is a sidecar under art/export (--art, default art/export): never name a mesh the
  game does not have;
- every successor and tender is in the roster (the core checks it too).
Exits 1 on an error."""
import os, re, sys

def parse(path):
    vs, cur = [], None
    for line in open(path):
        t = line.strip()
        if not t or t.startswith('#'):
            continue
        if t.startswith('vehicle '):
            cur = {'id': t.split()[1], 'capacity': []}
            vs.append(cur)
            continue
        if t == 'end':
            cur = None
            continue
        if cur is None:
            continue
        k, _, v = t.partition(' ')
        if k == 'capacity':
            cur['capacity'].append(v.split())
        else:
            cur[k] = v.strip().strip('"')
    return vs

def num(v, k, d=0):
    try:
        return int(v.get(k, d).split()[0])
    except (ValueError, AttributeError):
        return d

def model(v):
    n = re.sub(r'\s*\([^)]*\)$', '', v.get('name', v['id']))
    return re.sub(r' (cab car|middle car|power car|trailer|lead car)$', '', n)

def years(v):
    a, b = (int(x) for x in v.get('years', '0 0').split())
    return a, (b or 2100)

def main():
    args = sys.argv[1:]
    art = args[args.index('--art') + 1] if '--art' in args else 'art/export'
    vs = parse('content/vehicles.wbveh')
    ids = {v['id'] for v in vs}
    errors = []
    sidecars = set()
    for root, _, files in os.walk(art):
        sidecars |= {f[:-5] for f in files if f.endswith('.json')}
    for v in vs:
        for a in (v.get('asset', v['id']), v.get('trailer', '').split()[0] if v.get('trailer') else None):
            if a and a not in sidecars:
                errors.append(f"{v['id']}: asset {a} has no sidecar under {art}")
        for k in ('successor', 'tender'):
            if k in v and v[k] not in ids:
                errors.append(f"{v['id']}: {k} {v[k]} is not in the roster")
        if 'duty' not in v:
            errors.append(f"{v['id']}: no duty")
    # Dominance, year by year.
    def key(v):
        cap = v['capacity'][0][0] if v['capacity'] else ''
        return (v.get('mode', 'rail'), v.get('duty', ''), cap)
    def score(v):
        cap = int(v['capacity'][0][1]) if v['capacity'] else 0
        price, run = max(1, num(v, 'price')), max(1, num(v, 'running_cost'))
        # Where it can go counts too: a canal boat reaches more than a river one, a grass strip or a short runway
        # more airports than a long paved one.
        reach = (-{'canal': 1, 'river': 2, 'sea': 3}.get(v.get('waters', ''), 0),)
        if 'air' in v:
            a = v['air'].split()
            runway = a[a.index('runway') + 1:a.index('runway') + 3]
            reach = (-(runway[0] == 'paved'), -int(runway[1]))
        if cap:  # small and cheap against big and cheap per unit are both choices
            return (num(v, 'max_speed'), cap, -price, -price / cap, -run, -run / cap, num(v, 'reliability', 900), num(v, 'fare', 1000)) + reach
        return (num(v, 'max_speed'), num(v, 'power'), num(v, 'tractive'), -price, -run, num(v, 'reliability', 900))
    seen = set()
    for y in range(1850, 2051):
        groups = {}
        for v in vs:
            a, b = years(v)
            if a <= y <= b and v.get('duty') not in ('tender', None) and 'cab_rear' not in v['id'] and '_rear' not in v['id']:
                groups.setdefault(key(v), []).append(v)
        for g in groups.values():
            for p in g:
                for q in g:
                    if p is q or model(p) == model(q) or ('_cab' in p['id']) != ('_cab' in q['id']):  # a unit's cab cars against cab cars
                        continue
                    sp, sq = score(p), score(q)
                    if all(x >= z for x, z in zip(sp, sq)) and sp != sq and years(q)[1] - y >= 5:
                        msg = f"{model(p)} dominates {model(q)} ({key(q)[1]} {key(q)[2]})"
                        if msg not in seen:
                            seen.add(msg)
                            errors.append(f"{y}: {msg}")
    if '--table' in args:
        decs = list(range(1850, 2050, 10))
        groups = sorted({(v.get('mode', 'rail'), v.get('duty', '?')) for v in vs})
        print('| Mode | Duty | ' + ' | '.join(f"{d}s" for d in decs) + ' |')
        print('|---|---|' + '---|' * len(decs))
        for m, d in groups:
            cells = []
            for dec in decs:
                on = [v for v in vs if v.get('mode', 'rail') == m and v.get('duty') == d and years(v)[0] <= dec + 9 and years(v)[1] >= dec]
                ms = {model(v) for v in on}
                bs = {v.get('asset', v['id']) for v in on}
                cells.append(f"{len(ms)}/{len(bs)}" if on else '-')
            print(f"| {m} | {d} | " + ' | '.join(cells) + ' |')
    for e in errors:
        print('error:', e)
    print(f"{len(vs)} rows, {len({model(v) for v in vs})} models, {len({v.get('asset', v['id']) for v in vs})} bodies, {len(errors)} errors")
    return 1 if errors else 0

if __name__ == '__main__':
    sys.exit(main())
