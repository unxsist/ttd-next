#!/usr/bin/env python3
"""Is every model worth buying for something? (docs/design/fleet.md 6). Run from the repository root:
    python3 tools/content/fleet_value.py [--year Y] [--verbose]

For every fifth year from 1850 to 2050 it plays a set of routes for each mode and cargo (short to long, little to much
to carry, and for rail plain or wired track, for ships canal, river or sea, for aircraft each size of airport), sizes a
fleet of every design on sale to carry the route's traffic, and keeps the design that earns most a year after running
costs and depreciation. A model that never wins a route in any year it is on sale is reported: nobody would buy it.
A model that wins nearly every route of its kind for years is reported too: it leaves nothing to choose.

The economics are a simplified mirror of the core's (payment by distance with the cargo's patience, running cost per
economy year of 1,200 s, design life), with average speeds from power, mass and drag for trains; good enough to rank
models against each other, not to predict a game's money."""
import math, re, sys
from collections import defaultdict

G, RHO = 9.81, 1.2
ECON_YEAR_S = 1200.0           # an economy year: 12 months of 3,000 ticks at 30 ticks a second
TPS = 30

def parse_vehicles(path):
    vs, cur = [], None
    for line in open(path):
        t = line.strip()
        if not t or t.startswith('#'):
            continue
        if t.startswith('vehicle '):
            cur = {'id': t.split()[1], 'capacity': [], 'bogie': [], 'axle': []}
            vs.append(cur)
            continue
        if t == 'end':
            cur = None
            continue
        if cur is None:
            continue
        k, _, v = t.partition(' ')
        if k in ('capacity', 'bogie', 'axle'):
            cur[k].append(v.split())
        else:
            cur[k] = v.strip().strip('"')
    return vs

def parse_cargo(path):
    cs = {}
    for line in open(path):
        t = line.split('#')[0].split()
        if not t or t[0] != 'cargo':
            continue
        d = {'id': t[1]}
        for i, w in enumerate(t):
            if w in ('rate', 'base', 'fast', 'slow', 'floor', 'mass', 'handling'):
                d[w] = int(t[i + 1])
        cs[t[1]] = d
    return cs

def num(v, k, d=0):
    try:
        return int(str(v.get(k, d)).split()[0])
    except ValueError:
        return d

def years(v):
    a, b = (int(x) for x in v.get('years', '0 0').split())
    return a, (b or 2100)

def model(v):
    n = re.sub(r'\s*\([^)]*\)$', '', v.get('name', v['id']))
    return re.sub(r' (cab car|middle car|power car|trailer|lead car)$', '', n)

def pay(c, units, d_m, transit_s):
    """The core's payment (economy.cpp), per delivery."""
    t = transit_s * TPS
    f = 1000
    if t > c['fast']:
        late = t - c['fast']
        f = c['floor'] if late >= c['slow'] else 1000 - (1000 - c['floor']) * late / c['slow']
    return units * (d_m + c['base']) * c['rate'] / 1000 * f / 1e6

def train_speed(power_w, mass_kg, vmax, n_veh, grade=0.003):
    """The steady speed a train holds on the level with a little grade allowance (m/s), capped at vmax."""
    if power_w <= 0:
        return 0.0
    cda = 6.0 + 1.2 * n_veh
    lo, hi = 0.1, vmax
    for _ in range(40):
        v = (lo + hi) / 2
        need = (mass_kg * G * (0.0018 + grade) + 0.5 * RHO * cda * v * v) * v
        if need > power_w:
            hi = v
        else:
            lo = v
    return lo

class Design:
    """One way of serving a route: a vehicle or a train, what it carries, how fast it goes, what it costs."""
    def __init__(self, name, members, cap, speed, price, run, life, handling, avg=None, extra_s=0.0):
        self.name, self.members, self.cap, self.speed, self.price, self.run, self.life, self.handling = \
            name, members, cap, speed, price, run, life, handling
        self.avg, self.extra_s = avg, extra_s  # its own share of top speed held on average, and time lost at each end

def profit(dz, c, d_km, demand, overhead_s=60.0, avg=0.75, max_trips=None):
    if dz.cap <= 0 or dz.speed <= 0:
        return None
    v = dz.speed * (dz.avg if dz.avg is not None else avg)
    run_s = d_km * 1000 / v
    trip_s = 2 * run_s + 2 * dz.cap / max(1, dz.handling) + overhead_s + 2 * dz.extra_s
    per_vehicle = dz.cap * ECON_YEAR_S / trip_s
    if max_trips:  # an airport's runway and stands take only so many movements: a bigger aircraft carries more of them
        demand = min(demand, max_trips * dz.cap)
    unit = pay(c, 1, d_km * 1000, run_s + dz.cap / max(1, dz.handling))
    each = dz.run + dz.price / dz.life
    # A player buys as many as pay their way, up to what the route has to carry (at least one, to compare).
    best = None
    for k in sorted({1, max(1, math.floor(demand / per_vehicle)), max(1, math.ceil(demand / per_vehicle))}):
        p = unit * min(demand, k * per_vehicle) - k * each
        best = p if best is None or p > best else best
    return best

def designs_rail(vs, cargo, c, year, wired, grade=0.003, room=120000):
    on = [v for v in vs if v.get('mode', 'rail') == 'rail' and years(v)[0] <= year <= years(v)[1]]
    ok_track = lambda v: v.get('needs', '') in ('',) or (wired and v.get('needs') == 'electric')
    ids = {v['id']: v for v in vs}
    out = []
    engines = [v for v in on if v.get('role') == 'loco' and num(v, 'power') > 0 and not v['capacity'] and ok_track(v)]
    cars = [v for v in on if v.get('role') in ('coach', 'wagon') and v['capacity'] and v['capacity'][0][0] == cargo
            and not v['id'].startswith(('hst', 'maglev'))]
    for e in engines:
        tender = ids.get(e.get('tender', ''))
        for car in cars:
            used = num(e, 'length') + (num(tender, 'length') if tender else 0)
            mass = num(e, 'mass') + (num(tender, 'mass') if tender else 0)
            cap1 = int(car['capacity'][0][1])
            loaded = num(car, 'mass') + cap1 * c['mass']
            n = 0
            while used + num(car, 'length') <= room and n < 24:
                # it must start the train on a 1 % grade
                if num(e, 'tractive') < (mass + loaded) * G * (0.0035 + max(0.01, grade)):  # it must start the train on the ruling grade
                    break
                used += num(car, 'length')
                mass += loaded
                n += 1
            if n == 0:
                continue
            vmax = min(x for x in [num(e, 'max_speed'), num(car, 'max_speed') or 10**9]) / 1000
            speed = train_speed(num(e, 'power'), mass, vmax, n + 1, grade)
            price = num(e, 'price') + (num(tender, 'price') if tender else 0) + n * num(car, 'price')
            run = num(e, 'running_cost') + (num(tender, 'running_cost') if tender else 0) + n * num(car, 'running_cost')
            pw = num(e, 'power') / mass  # W/kg: a light, strong train gets to speed sooner
            out.append(Design(f'{model(e)} + {n} x {model(car)}', [model(e), model(car)], n * cap1, speed, price, run,
                              num(e, 'life', 30), c['handling'] * n, avg=0.45 + 0.4 * min(1.0, pw / 15),
                              extra_s=0 if e.get('cab') == 'both' else 90))  # an engine with one cab runs round at each end
    # Units and railcars: their cars carry; a set fills the platform.
    units = defaultdict(list)
    for v in on:
        if v.get('role') == 'loco' and v['capacity'] and v['capacity'][0][0] == cargo and ok_track(v) and not v['id'].startswith(('hst', 'maglev')):
            units[re.sub(r'_(cab|mid|cab_rear)$', '', v['id'])].append(v)
    for stem, cs in units.items():
        cab = next((x for x in cs if x['id'].endswith('_cab') or x['id'] == stem), None)
        mid = next((x for x in cs if x['id'].endswith('_mid')), None)
        rear = next((x for x in cs if x['id'].endswith('_cab_rear')), None)
        parts = [cab] + ([rear] if rear else [])
        used = sum(num(p, 'length') for p in parts)
        while mid and used + num(mid, 'length') <= room and len(parts) < 10:
            parts.append(mid)
            used += num(mid, 'length')
        cap = sum(int(p['capacity'][0][1]) for p in parts)
        mass = sum(num(p, 'mass') + int(p['capacity'][0][1]) * c['mass'] for p in parts)
        speed = train_speed(sum(num(p, 'power') for p in parts), mass, num(cab, 'max_speed') / 1000, len(parts), grade)
        pw = sum(num(p, 'power') for p in parts) / mass
        out.append(Design(f'{model(cab)} x{len(parts)}', [model(cab)], cap, speed, sum(num(p, 'price') for p in parts),
                          sum(num(p, 'running_cost') for p in parts), num(cab, 'life', 30), c['handling'] * len(parts),
                          avg=0.45 + 0.4 * min(1.0, pw / 15)))
    return out

def designs_single(vs, mode, cargo, c, year, allow):
    out = []
    for v in vs:
        if v.get('mode', 'rail') != mode or not (years(v)[0] <= year <= years(v)[1]) or not allow(v):
            continue
        caps = [x for x in v['capacity'] if x[0] == cargo]
        if not caps:
            continue
        cap = int(caps[0][1])
        speed = num(v, 'max_speed') / 1000
        out.append(Design(model(v), [model(v)], cap, speed, num(v, 'price'), num(v, 'running_cost'), num(v, 'life', 20), c['handling']))
    return out

def main():
    vs = parse_vehicles('content/vehicles.wbveh')
    cs = parse_cargo('content/cargo.wbdata')
    verbose = '--verbose' in sys.argv
    only = int(sys.argv[sys.argv.index('--year') + 1]) if '--year' in sys.argv else None
    wins = defaultdict(set)       # model -> years it won some route
    share = defaultdict(list)     # (mode, cargo, year) -> winners per route
    on_years = defaultdict(set)
    for v in vs:
        a, b = years(v)
        for y in range(max(1850, a), min(2050, b) + 1, 5):
            on_years[(v.get('mode', 'rail'), model(v))].add(y)
    cargos = sorted(cs)
    for year in ([only] if only else range(1850, 2051, 5)):
        for cargo in cargos:
            c = cs[cargo]
            scen = []
            for wired, grade, room in ((False, 0.003, 120000), (True, 0.003, 120000), (False, 0.02, 120000), (False, 0.003, 240000)):
                ds = designs_rail(vs, cargo, c, year, wired, grade, room)  # plain or wired, level or hilly, short or long platforms
                for d in (0.8, 2, 5, 15):
                    for dem in (500, 3000, 15000):
                        scen.append(('rail', ds, d, dem, 60.0, 0.7, None))
            road = designs_single(vs, 'road', cargo, c, year, lambda v: True)
            for d in (0.3, 1, 3, 8):
                for dem in (200, 1500, 6000):
                    scen.append(('road', road, d, dem, 30.0, 0.65, None))
            for wat in (1, 2, 3):  # a canal, a river, the sea: a ship rated for shallower water goes anywhere deeper
                ships = designs_single(vs, 'water', cargo, c, year, lambda v, wat=wat: {'canal': 1, 'river': 2, 'sea': 3}.get(v.get('waters'), 9) <= wat)
                for d in (1, 3, 10):
                    for dem in (500, 3000, 12000):
                        scen.append(('water', ships, d, dem, 120.0, 0.9, None))
            for surface, tiles in (('grass', 48), ('paved', 100), ('paved', 200), ('paved', 280)):
                def fits(v, surface=surface, tiles=tiles):
                    a = v.get('air', '').split()
                    if 'runway' not in a:
                        return False
                    s, t = a[a.index('runway') + 1], int(a[a.index('runway') + 2])
                    return t <= tiles and (s == 'grass' or surface == 'paved')
                air = designs_single(vs, 'air', cargo, c, year, fits)
                for d in (5, 15, 40):
                    for dem in (300, 2000, 8000):
                        scen.append(('air', air, d, dem, 240.0, 0.8, 30))
            for mode, ds, d, dem, over, avg, cap_trips in scen:
                best, bp = None, None
                for dz in ds:
                    p = profit(dz, c, d, dem, over, avg, cap_trips)
                    if p is not None and (bp is None or p > bp):
                        best, bp = dz, p
                if best is None or bp <= 0:
                    continue
                for m in best.members:
                    wins[(mode, m)].add(year)
                share[(mode, cargo, year)].append((best.members[0], len({dz.members[0] for dz in ds})))
                if verbose:
                    print(f'{year} {mode:5} {cargo:10} {d:>4} km {dem:>6}/yr: {best.name} ({bp:,.0f} a year)')
    print('Models that never win a route in any year they are on sale (nobody would buy them):')
    exempt = {model(v) for v in vs if v.get('role') in ('tender', 'brake') or v.get('needs') in ('highspeed', 'maglev')}
    lost = [k for k in sorted(on_years) if not wins.get(k) and k[1] not in exempt]
    for mode, m in lost:
        ys = sorted(on_years[(mode, m)])
        print(f'  {mode:5} {m}  ({ys[0]}-{ys[-1]})')
    print('Models that win a route in under a third of their years:')
    for k in sorted(on_years):
        if wins.get(k) and len(wins[k]) * 3 < len(on_years[k]):
            print(f'  {k[0]:5} {k[1]}  wins in {len(wins[k])} of {len(on_years[k])} sampled years')
    print('One model wins over 80 % of its mode\'s routes in a decade, with three or more on sale (nothing to choose):')
    hog = defaultdict(list)
    for (mode, cargo, year), ws in share.items():
        hog[(mode, cargo, year // 10 * 10)].extend(ws)
    flagged = defaultdict(list)
    for (mode, cargo, dec), ws in sorted(hog.items()):
        names = [w for w, n in ws if n >= 3]
        if len(names) < len(ws) / 2:
            continue
        top = max(set(names), key=names.count)
        if names.count(top) > 0.8 * len(names):
            flagged[(mode, dec, top)].append(cargo)
    for (mode, dec, top), cg in sorted(flagged.items()):
        print(f'  {mode:5} {dec}s: {top} ({", ".join(cg)})')
    print(f'{len(lost)} never chosen, of {len(on_years)} models')

if __name__ == '__main__':
    main()
