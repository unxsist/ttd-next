#!/usr/bin/env python3
"""Writes the fleet part of content/vehicles.wbveh: the new models of docs/design/fleet.md (sections 3 and 4) whose
art has landed. Each row is written only once its body's sidecar is in art/export/ (never name a mesh the game does not
have); lengths, axles, bogies and beams come from the sidecar, the numbers from the tables below. Run from the
repository root:
    python3 tools/content/fleet_rows.py            # replaces the part between '# ---- fleet ----' and '# ---- end fleet ----'
    python3 tools/content/fleet_rows.py --list     # says which models are in, and which still wait for their art
Road vehicles are tools/content/road_roster.py's."""
import json, os, re, sys

ART = 'art/export'

# Bodies whose sidecar has landed but whose mesh is not yet imported into the build being made (the integrator's import
# batches): their rows wait, so the build never names a mesh it does not have. One id a line; '#' comments.
HOLD_FILE = 'tools/content/fleet_hold.txt'
HOLD = {l.split('#')[0].strip() for l in open(HOLD_FILE)} - {''} if os.path.exists(HOLD_FILE) else set()

def sidecar(cat, aid):
    p = f'{ART}/{cat}/{aid}.json'
    return json.load(open(p)) if os.path.exists(p) and aid not in HOLD else None

def kmh(v): return int(round(v * 1000 / 3.6))
def mm(m): return int(round(m * 1000))

def rail_geometry(d):
    """length, bogies, rigid axles and guide points from a rolling sidecar (position from the front = length/2 + y)."""
    L = d.get('length_over_couplers') or d['length']
    half = L / 2
    out = [f'  length {mm(L)}']
    pivots = sorted(d.get('bogie_pivots', []), key=lambda b: b['y'])
    axles = sorted(d.get('axles', []), key=lambda a: a['y'])
    piv_pos = []
    for b in pivots:
        on = [a for a in axles if a.get('on') == b['mesh'] and abs(a['y'] - b['y']) <= b.get('wheelbase', 4) / 2 + 0.6]
        r = on[0]['radius'] if on else 0.45
        offs = ' '.join(str(mm(a['y'] - b['y'])) for a in on)
        out.append(f'  bogie {mm(half + b["y"])} {mm(r)} {offs}'.rstrip())
        piv_pos.append(mm(half + b['y']))
    rigid = [a for a in axles if a.get('on') in (None, 'body')]
    for a in rigid:
        out.append(f'  axle {mm(half + a["y"])} {mm(a["radius"])}' + (' driver' if a.get('driven') else ''))
    rpos = [mm(half + a['y']) for a in rigid]
    if len(piv_pos) >= 2:
        g = (piv_pos[0], piv_pos[-1])
    elif len(piv_pos) == 1 and rpos:  # a leading (or trailing) bogie and a rigid wheelbase: the bogie and the middle of the rigid axles
        mid = (rpos[0] + rpos[-1]) // 2
        g = tuple(sorted((piv_pos[0], mid)))
    elif rpos:
        g = (rpos[0], rpos[-1])
    else:
        g = (mm(L * 0.2), mm(L * 0.8))
    out.append(f'  guide {g[0]} {g[1]}')
    return out

# ---- Rail (docs/design/fleet.md 3.2, 3.3) ----------------------------------------------------------------------------
# id: name, duty, maker, role, years, km/h, kW, tractive kN, mass t, price, running cost, life, reliability, traction,
#     extra keys (cab, capacity, tender, successor, needs, fare, stays_with_engine)
RAIL = [
    # The early tender engines and their tender.
    # Each engine has its own tender (it wears the engine's livery).
    ('tender_1850_a', 'Lapwing four-wheel tender', 'tender', 'Ashby & Kell', 'tender', (1850, 1885), 0, 0, 0, 16, 700, 60, 35, 0, None,
     dict(stays_with_engine=True)),
    ('tender_1850_b', 'Dunlin six-wheel tender', 'tender', 'Northgate Works', 'tender', (1850, 1890), 0, 0, 0, 20, 800, 70, 35, 0, None,
     dict(stays_with_engine=True)),
    ('tender_1865_a', 'Plover six-wheel tender', 'tender', 'Ashby & Kell', 'tender', (1865, 1905), 0, 0, 0, 22, 900, 80, 35, 0, None,
     dict(stays_with_engine=True)),
    ('tender_early_a', 'Dotterel six-wheel tender', 'tender', 'Calderbank Foundry', 'tender', (1878, 1930), 0, 0, 0, 24, 1000, 80, 40, 0, None,
     dict(stays_with_engine=True)),
    ('loco_single_1850_a', 'Lapwing class 2-2-2', 'express', 'Ashby & Kell', 'loco', (1850, 1885), 80, 220, 32, 28, 4800, 800, 35, 880, 'steam',
     dict(cab='front', tender='tender_1850_a', successor='loco_express_a')),
    ('loco_early_1850_a', 'Dunlin class 0-4-2', 'mixed', 'Northgate Works', 'loco', (1850, 1890), 50, 200, 48, 30, 3800, 650, 35, 920, 'steam',
     dict(cab='front', tender='tender_1850_b', successor='loco_goods_1880_a')),
    ('loco_passenger_1865_a', 'Plover class 2-4-0', 'mixed', 'Ashby & Kell', 'loco', (1865, 1905), 85, 320, 50, 34, 5600, 950, 35, 900, 'steam',
     dict(cab='front', tender='tender_1865_a', successor='loco_mixed_1906_a')),
    ('loco_goods_1880_a', 'Dotterel class 0-6-0 goods', 'freight', 'Calderbank Foundry', 'loco', (1878, 1930), 55, 380, 80, 38, 6000, 950, 40, 930, 'steam',
     dict(cab='front', tender='tender_early_a', successor='loco_heavy_1911_a')),
    # The big steam of 1906-1968.
    ('tender_large_a', 'Osprey large tender', 'tender', 'Northgate Works', 'tender', (1906, 1965), 0, 0, 0, 46, 2000, 120, 40, 0, None,
     dict(stays_with_engine=True)),
    ('loco_mixed_1906_a', 'Osprey class 4-6-0', 'mixed', 'Northgate Works', 'loco', (1906, 1960), 105, 900, 110, 70, 11000, 1700, 40, 920, 'steam',
     dict(cab='front', tender='tender_large_a', successor='loco_mixed_1946_a')),
    ('tender_large_b', 'Bittern large tender', 'tender', 'Calderbank Foundry', 'tender', (1911, 1965), 0, 0, 0, 48, 2000, 120, 40, 0, None,
     dict(stays_with_engine=True)),
    ('loco_heavy_1911_a', 'Bittern class 2-8-0', 'freight', 'Calderbank Foundry', 'loco', (1911, 1965), 70, 1000, 160, 72, 12500, 1900, 40, 920, 'steam',
     dict(cab='front', tender='tender_large_b', successor='loco_heavy_1954_a')),
    ('tender_large_c', 'Goshawk large tender', 'tender', 'Ashby & Kell', 'tender', (1922, 1958), 0, 0, 0, 50, 2200, 120, 35, 0, None,
     dict(stays_with_engine=True)),
    ('loco_express_1922_a', 'Goshawk class 4-6-0 express', 'express', 'Ashby & Kell', 'loco', (1922, 1958), 135, 1300, 120, 80, 14000, 2200, 35, 890, 'steam',
     dict(cab='front', tender='tender_large_c', successor='loco_stream_1937_a')),
    ('tender_late_a', 'High-sided tender', 'tender', 'Northgate Works', 'tender', (1946, 1968), 0, 0, 0, 50, 2200, 120, 30, 0, None,
     dict(stays_with_engine=True)),
    ('loco_mixed_1946_a', 'Redstart class 2-6-0', 'mixed', 'Northgate Works', 'loco', (1946, 1966), 100, 950, 125, 60, 12000, 1500, 30, 950, 'steam',
     dict(cab='front', tender='tender_late_a', successor='loco_diesel_1959_bobo_a')),
    ('loco_heavy_1954_a', 'Fieldfare class 2-10-0', 'freight', 'Calderbank Foundry', 'loco', (1952, 1968), 80, 1500, 200, 88, 17000, 2300, 30, 920, 'steam',
     dict(cab='front', tender='tender_late_a', successor='loco_diesel_1976_heavy_a')),
    # Units and railcars.
    ('emu_1932_a_cab', 'Starling cab car', 'suburban', 'Harrowfield Electric', 'loco', (1930, 1975), 90, 250, 40, 38, 6000, 600, 35, 920, 'electric',
     dict(cab='front', needs='electric', capacity=('passengers', 60), successor='emu_1970_a_cab')),
    ('emu_1932_a_mid', 'Starling middle car', 'suburban', 'Harrowfield Electric', 'loco', (1930, 1975), 90, 250, 40, 36, 6000, 600, 35, 920, 'electric',
     dict(cab='none', needs='electric', capacity=('passengers', 70), successor='emu_1970_a_mid')),
    ('emu_1932_a_cab_rear', 'Starling cab car (rear)', 'suburban', 'Harrowfield Electric', 'loco', (1930, 1975), 90, 250, 40, 38, 6000, 600, 35, 920, 'electric',
     dict(cab='front', needs='electric', capacity=('passengers', 60), successor='emu_1970_a_cab_rear')),
    ('dmu_1936_a', 'Dipper diesel railcar', 'local', 'Brennock Engineering', 'loco', (1934, 1965), 120, 300, 40, 30, 9000, 1100, 30, 880, 'diesel',
     dict(cab='both', capacity=('passengers', 60), successor='dmu_1956_a_cab')),
    ('dmu_1956_a_cab', 'Grebe cab car', 'local', 'Brennock Engineering', 'loco', (1956, 2000), 110, 180, 30, 32, 7500, 800, 35, 920, 'diesel',
     dict(cab='front', capacity=('passengers', 64), successor='dmu_1985_a_cab')),
    ('dmu_1956_a_cab_rear', 'Grebe cab car (rear)', 'local', 'Brennock Engineering', 'loco', (1956, 2000), 110, 180, 30, 32, 7500, 800, 35, 920, 'diesel',
     dict(cab='front', capacity=('passengers', 64), successor='dmu_1985_a_cab_rear')),
    ('dmu_1985_a_cab', 'Sanderling cab car', 'local', 'Vale Traction', 'loco', (1986, 2035), 120, 300, 45, 38, 10000, 900, 35, 950, 'diesel',
     dict(cab='front', capacity=('passengers', 70), successor='dmu_2018_a_cab')),
    ('dmu_1985_a_cab_rear', 'Sanderling cab car (rear)', 'local', 'Vale Traction', 'loco', (1986, 2035), 120, 300, 45, 38, 10000, 900, 35, 950, 'diesel',
     dict(cab='front', capacity=('passengers', 70), successor='dmu_2018_a_cab_rear')),
    ('dmu_2018_a_cab', 'Wagtail cab car', 'local', 'Vale Traction', 'loco', (2018, 0), 160, 450, 60, 45, 15000, 1300, 35, 930, 'diesel',
     dict(cab='front', capacity=('passengers', 64))),
    ('dmu_2018_a_mid', 'Wagtail middle car', 'local', 'Vale Traction', 'loco', (2018, 0), 160, 450, 60, 43, 15000, 1300, 35, 930, 'diesel',
     dict(cab='none', capacity=('passengers', 76))),
    ('dmu_2018_a_cab_rear', 'Wagtail cab car (rear)', 'local', 'Vale Traction', 'loco', (2018, 0), 160, 450, 60, 45, 15000, 1300, 35, 930, 'diesel',
     dict(cab='front', capacity=('passengers', 64))),
    # Diesels.
    ('loco_shunter_1952_a', 'Moorhen diesel shunter', 'trip', 'Brennock Engineering', 'loco', (1952, 2000), 45, 300, 150, 48, 7000, 600, 40, 960, 'diesel',
     dict(cab='both')),
    ('loco_diesel_1959_bobo_a', 'Jackdaw class diesel', 'mixed', 'Brennock Engineering', 'loco', (1959, 1995), 120, 750, 180, 72, 13000, 1500, 35, 900, 'diesel',
     dict(cab='both', successor='loco_diesel_2005_a')),
    ('loco_diesel_1976_heavy_a', 'Buzzard class heavy diesel', 'freight', 'Calderbank Foundry', 'loco', (1976, 2030), 130, 2400, 450, 126, 28000, 3000, 35, 940, 'diesel',
     dict(cab='both', successor='loco_auto_2040_a')),
    ('hst_1976_a_power', 'Harrier power car', 'express', 'Northgate Works', 'loco', (1976, 2015), 200, 1700, 80, 70, 38000, 3500, 35, 880, 'diesel',
     dict(cab='front')),
    ('hst_1976_a_power_rear', 'Harrier power car (rear)', 'express', 'Northgate Works', 'loco', (1976, 2015), 200, 1700, 80, 70, 38000, 3500, 35, 880, 'diesel',
     dict(cab='front')),
    # Coaches and vans.
    ('coach_4w_1850_a', 'Four-wheel carriage', 'coach', 'Saltmarsh Carriage & Wagon', 'coach', (1850, 1895), 0, 0, 0, 9, 700, 70, 40, 0, None,
     dict(capacity=('passengers', 24), successor='coach_a')),
    ('coach_brake_4w_1850_a', 'Four-wheel brake carriage', 'coach', 'Saltmarsh Carriage & Wagon', 'brake', (1850, 1895), 0, 0, 0, 9, 800, 80, 40, 0, None,
     dict(capacity=('mail', 10), successor='coach_brake_a')),
    ('coach_saloon_1905_a', 'Saloon car', 'coach', 'Saltmarsh Carriage & Wagon', 'coach', (1905, 1960), 0, 0, 0, 30, 3200, 300, 40, 0, None,
     dict(capacity=('passengers', 28), fare=1400)),
    ('coach_mail_1935_a', 'Bogie mail van', 'coach', 'Saltmarsh Carriage & Wagon', 'coach', (1935, 2015), 0, 0, 0, 30, 2600, 200, 40, 0, None,
     dict(capacity=('mail', 60))),
    ('coach_1995_a', 'Intercity coach', 'coach', 'Saltmarsh Carriage & Wagon', 'coach', (1976, 0), 200, 0, 0, 36, 8000, 500, 35, 0, None,
     dict(capacity=('passengers', 76))),  # also the Harrier's trailers
    # Wagons.
    ('wagon_mineral_1930_a', 'Steel mineral wagon', 'wagon', 'Saltmarsh Carriage & Wagon', 'wagon', (1925, 1985), 0, 0, 0, 30, 900, 70, 40, 0, None,
     dict(capacity=('coal', 24), successor='wagon_hopper_1970_a')),
]

# ---- Water (3.5): id, asset, name, years, waters, km/h, cargo rows {cargo: units}, price, running cost, life ----------
BULK = ('coal', 'grain', 'iron_ore', 'pulp', 'wood', 'planks', 'flour', 'goods', 'paper', 'steel')
WATER = [
    ('collier', 'ship_collier_1860_a', 'Steam collier', (1860, 1935), 'river', 15,
     {c: 300 for c in ('coal', 'iron_ore', 'grain', 'goods', 'steel', 'wood', 'planks')}, 5000, 900, 35),
    ('steamer', 'ship_steamer_1895_a', 'River steamer', (1895, 1960), 'river', 20, {'passengers': 400}, 12000, 2000, 35),
    ('bulk1960', 'ship_bulk_1960_a', 'Bulk coaster', (1960, 2040), 'river', 22, {c: 1500 for c in BULK}, 26000, 4200, 35),
    ('tanker1960', 'ship_bulk_1960_tank_a', 'Product tanker', (1960, 2040), 'river', 22, {'oil': 1400, 'fuel': 1400}, 26000, 4000, 35),
    ('hydrofoil', 'ship_hydrofoil_1965_a', 'Hydrofoil', (1965, 2010), 'river', 60, {'passengers': 150}, 24000, 4500, 25),
    ('containerbarge', 'ship_containerbarge_1990_a', 'Container barge', (1990, 0), 'canal', 14, {'goods': 600}, 14000, 1500, 40),
    ('waterbus', 'ship_waterbus_1998_a', 'Water bus', (1998, 0), 'canal', 20, {'passengers': 100}, 6000, 700, 30),
    ('pushconvoy', 'ship_pushconvoy_2025_a', 'Electric push convoy', (2025, 0), 'canal', 12, {c: 800 for c in BULK}, 20000, 1100, 40),
    ('eferry', 'ship_eferry_2035_a', 'Electric ferry', (2035, 0), 'sea', 35, {'passengers': 800}, 45000, 3500, 35),
]

# ---- Air (3.6). Runways fit the layouts of content/airports.wbdata: the airfield's grass 48 tiles, the airport's paved
# 100, the city airport's 200, the international 280. id, name, years, seats, bags, km/h cruise, approach km/h, cruise level m, runway, tiles, fee, price, running, life
AIR = [
    ('aircraft_1928_trimotor_a', 'Ibis trimotor', (1926, 1945), 12, 20, 180, 100, 180, 'grass', 44, 300, 6000, 1100, 20),
    ('aircraft_1947_propliner_a', 'Fulmar propliner', (1946, 1968), 60, 60, 480, 180, 300, 'paved', 100, 1600, 26000, 4200, 25),
    ('aircraft_1962_commuter_a', 'Puffin commuter', (1960, 2000), 44, 40, 450, 160, 250, 'grass', 48, 900, 18000, 2600, 25),
    ('aircraft_1971_jumbo_a', 'Pelican jumbo', (1970, 2010), 380, 400, 900, 270, 500, 'paved', 200, 9000, 160000, 22000, 30),
    ('aircraft_1989_narrowbody_a', 'Kite narrowbody', (1988, 2040), 160, 150, 820, 250, 450, 'paved', 140, 4000, 70000, 8500, 30),
    ('aircraft_1996_regional_a', 'Shearwater regional', (1995, 2040), 80, 60, 650, 210, 400, 'paved', 100, 2200, 40000, 4800, 30),
    ('aircraft_1958_quadjet_a', 'Gannet jet', (1958, 1985), 150, 150, 900, 260, 450, 'paved', 200, 3500, 75000, 12000, 25),
    ('aircraft_1933_feeder_a', 'Chough feeder', (1933, 1952), 8, 10, 210, 100, 150, 'grass', 36, 150, 4500, 700, 20),
    ('aircraft_1932_large_a', 'Bustard airliner', (1931, 1950), 38, 40, 190, 110, 200, 'grass', 48, 700, 14000, 2600, 20),
    ('aircraft_2046_bwb_a', 'Skimmer blended wing', (2046, 0), 450, 400, 900, 260, 500, 'paved', 250, 9000, 200000, 20000, 30),
    ('aircraft_2038_ecommuter_a', 'Swallow electric commuter', (2035, 0), 19, 10, 400, 150, 200, 'grass', 40, 500, 15000, 900, 20),
]

def roster_ids():
    """The ids of content/vehicles.wbveh outside the fleet part, and the fleet's own rows that have landed."""
    s = open('content/vehicles.wbveh').read()
    if '# ---- fleet ----' in s:
        s = s[:s.index('# ---- fleet ----')] + s[s.index('# ---- end fleet ----'):]
    ids = set(re.findall(r'^vehicle (\S+)$', s, re.M))
    landed = {r[0] for r in RAIL if sidecar('rolling', r[0]) is not None}
    ids |= {r[0] for r in RAIL if r[0] in landed and (not r[15].get('tender') or r[15]['tender'] in landed)}  # an engine waits for its tender
    return ids

def rail_rows():
    rows, waiting = [], []
    ids = roster_ids()
    for (vid, name, duty, maker, role, years, speed, kw, kn, t, price, run, life, rel, traction, x) in RAIL:
        d = sidecar('rolling', vid)
        if d is None or (x.get('tender') and x['tender'] not in ids):  # a steam engine waits for its tender
            waiting.append(vid)
            continue
        r = [f'vehicle {vid}', f'  name "{name}"', f'  duty {duty}', f'  maker "{maker}"']
        if x.get('successor') in ids: r.append(f'  successor {x["successor"]}')
        if x.get('tender'): r.append(f'  tender {x["tender"]}')
        r.append(f'  role {role}')
        r += rail_geometry(d)
        r.append(f'  mass {t * 1000}')
        if kw: r += [f'  power {kw * 1000}', f'  tractive {kn * 1000}']
        if speed: r.append(f'  max_speed {kmh(speed)}')
        r.append(f'  brake {550 if role == "wagon" else 800}')
        r += [f'  price {price}', f'  running_cost {run}']
        if 'capacity' in x: r.append(f'  capacity {x["capacity"][0]} {x["capacity"][1]}')
        if 'fare' in x: r.append(f'  fare {x["fare"]}')
        if 'cab' in x: r.append(f'  cab {x["cab"]}')
        if x.get('stays_with_engine'): r.append('  stays_with_engine')
        r += [f'  years {years[0]} {years[1]}', f'  life {life}']
        if rel: r.append(f'  reliability {rel}')
        if traction: r.append(f'  traction {traction}')
        if 'needs' in x: r.append(f'  needs {x["needs"]}')
        rows.append('\n'.join(r + ['end', '']))
    return rows, waiting

def water_rows():
    rows, waiting = [], []
    for (hid, asset, name, years, waters, speed, cargo, price, run, life) in WATER:
        d = sidecar('ship', asset)
        if d is None:
            waiting.append(asset)
            continue
        beam = mm(d['beam']) if 'beam' in d else mm(d['bounds']['max'][0] - d['bounds']['min'][0])
        for c, units in cargo.items():
            label = {'iron_ore': 'ore'}.get(c, c)
            duty = 'passenger' if c == 'passengers' else ('mail' if c == 'mail' else 'freight_water')
            rows.append('\n'.join([f'vehicle {hid}_{c}', f'  name "{name} ({label})"', f'  duty {duty}', '  mode water', f'  waters {waters}',
                                   f'  length {mm(d["length"])}', f'  beam {beam}', f'  max_speed {kmh(speed)}', f'  price {price}',
                                   f'  running_cost {run}', f'  capacity {c} {units}', f'  years {years[0]} {years[1]}', f'  life {life}',
                                   f'  asset {asset}', 'end', '']))
    return rows, waiting

def air_rows():
    rows, waiting = [], []
    for (aid, name, years, seats, bags, cruise, approach, level, surface, tiles, fee, price, run, life) in AIR:
        d = sidecar('aircraft', aid)
        if d is None:
            waiting.append(aid)
            continue
        rows.append('\n'.join([f'vehicle {aid}', f'  name "{name}"', '  duty airliner', '  mode air', '  role coach', f'  length {mm(d["length"])}',
                               f'  mass {seats * 250 + 4000}', f'  max_speed {kmh(cruise)}', f'  price {price}', f'  running_cost {run}',
                               f'  capacity passengers {seats}', f'  capacity2 mail {bags}',
                               f'  air approach {kmh(approach)} cruise_level {level} runway {surface} {tiles} fee {fee}',
                               f'  years {years[0]} {years[1]}', f'  life {life}', 'end', '']))
    return rows, waiting

# Existing rows that move to a variant body once it lands: row ids -> (sidecar category, variant asset).
# (rows) -> (sidecar category, variant asset, the body they use until it is in).
RETARGET = {
    ('motorbarge_oil', 'motorbarge_fuel'): ('ship', 'ship_motorbarge_1905_tank_a', 'ship_motorbarge_1905_a'),
    ('motorbarge1965_oil', 'motorbarge1965_fuel'): ('ship', 'ship_motorbarge_1965_tank_a', 'ship_motorbarge_1965_a'),
    ('coaster_oil', 'coaster_fuel'): ('ship', 'ship_coaster_1935_tank_a', 'ship_coaster_1935_a'),
}

def set_keys(s, vid, keys):
    """Sets (or with None removes) keys of an existing row; returns the text and whether it changed."""
    m = re.search(r'^vehicle ' + vid + r'\n(.*?)^end$', s, re.M | re.S)
    if m is None:
        return s, False
    body = m.group(1)
    for k, v in keys.items():
        line = re.search(r'^  ' + k + r' .*\n', body, re.M)
        new = f'  {k} {v}\n' if v is not None else ''
        if line:
            body = body[:line.start()] + new + body[line.end():]
        elif v is not None:  # a new key goes after the maker (or the name)
            at = re.search(r'^  (maker|name) .*\n', body, re.M)
            body = body[:at.end()] + new + body[at.end():]
    return s[:m.start(1)] + body + s[m.end(1):], body != m.group(1)

def retarget(s):
    moved = []
    for rows, (cat, asset, base) in RETARGET.items():
        use = asset if sidecar(cat, asset) is not None else base
        for vid in rows:
            s, changed = set_keys(s, vid, {'asset': use})
            if changed:
                moved.append(f'{vid}->{use}')
    # Borrows paid back once their replacement is in (docs/design/fleet.md 5).
    ic = sidecar('rolling', 'coach_1995_a') is not None
    s, changed = set_keys(s, 'coach_1970_a', {'years': '1966 2025' if ic else '1966 2035', 'successor': 'coach_1995_a' if ic else None})
    if changed:
        moved.append('coach_1970_a years')
    return s, moved

def main():
    parts = [rail_rows(), water_rows(), air_rows()]
    if '--list' in sys.argv:
        for (rows, waiting), mode in zip(parts, ('rail', 'water', 'air')):
            ins = [re.match(r'vehicle (\S+)', r).group(1) for r in rows]
            print(f'{mode}: in {len(ins)}: {" ".join(ins) or "-"}')
            print(f'{mode}: waiting for art {len(waiting)}: {" ".join(waiting) or "-"}')
        return 0
    body = ''.join('\n'.join(rows) for rows, _ in parts)
    block = ('# ---- fleet ---- (tools/content/fleet_rows.py writes this part from art/export sidecars; docs/design/fleet.md)\n\n'
             + body + '# ---- end fleet ----\n')
    p = 'content/vehicles.wbveh'
    s = open(p).read()
    if '# ---- fleet ----' in s:
        a = s.index('# ---- fleet ----')
        b = s.index('# ---- end fleet ----') + len('# ---- end fleet ----\n')
        s = s[:a] + block + s[b:]
    else:
        s = s.rstrip('\n') + '\n\n' + block
    s, moved = retarget(s)
    if moved:
        print('retargeted:', ' '.join(moved))
    open(p, 'w').write(s)
    print(f'wrote {sum(len(r) for r, _ in parts)} rows')
    return 0

if __name__ == '__main__':
    sys.exit(main())
