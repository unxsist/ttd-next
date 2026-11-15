#!/usr/bin/env python3
"""Writes content/roadvehicles.wbveh.part: the road vehicle roster (docs/core/api.md 20), from the
art sidecars in art/export/roadveh/ (lengths, axle positions). Run from the repository root:
    python3 tools/content/road_roster.py --write
writes it into content/vehicles.wbveh between the markers '# ---- road ----' and '# ---- end road ----' (without
--write it prints it). The roster's design is docs/design/fleet.md."""
import json, os, sys

def side(aid):
    return json.load(open(f"art/export/roadveh/{aid}.json"))

def axles(d):
    ys = sorted({w["at"][1] for w in d["parts"] if w.get("kind") == "wheel"})
    L = d["length"]
    return int(round((L / 2 + ys[0]) * 1000)), int(round((L / 2 + ys[-1]) * 1000)), int(round(L * 1000))

# Bodies landed but not yet imported into the build being made wait (tools/content/fleet_hold.txt, see fleet_rows.py).
HOLD = {l.split("#")[0].strip() for l in open("tools/content/fleet_hold.txt")} - {""} if os.path.exists("tools/content/fleet_hold.txt") else set()
def landed(aid): return os.path.exists(f"art/export/roadveh/{aid}.json") and aid not in HOLD

# Own names (never real makers'). km/h -> mm/s.
def mms(kmh): return int(round(kmh * 1000 / 3.6))

out = []
def vehicle(vid, name, asset, years, life, kmh, mass, power, tractive, brake, price, run, cargo, cap, traction,
            trailer=None, reliability=880, duty=None, maker=None, successor=None, fare=None):
    d = side(asset)
    f, r, L = axles(d)
    if "length_with_horses" in d:  # a horse-drawn vehicle is as long as its team and the cart (the horses walk ahead of it)
        ahead = int(round(d["length_with_horses"] * 1000)) - L
        f, r, L = f + ahead, r + ahead, L + ahead
    if duty is None: duty = "town_bus" if cargo == "passengers" else ("mail" if cargo == "mail" else "lorry")
    lines = [f"vehicle {vid}", f'  name "{name}"', f"  duty {duty}"] + ([f'  maker "{maker}"'] if maker else []) + \
            ([f"  successor {successor}"] if successor else []) + ["  mode road", "  role coach" if cargo in ("passengers", "mail") else "  role wagon"]
    if asset != vid: lines.append(f"  asset {asset}")
    if trailer:
        t = side(trailer)
        tl = int(round(t["length"] * 1000))
        # The fifth wheel (or a bendy bus's turntable): the sidecar's hitch, else over the tractor's rear axle.
        hitch = int(round((d["length"] / 2 + d["hitch"][1]) * 1000)) if "hitch" in d else r
        pin = t.get("kingpin") or t.get("hitch")  # the trailer's kingpin (the rear section's turntable pin), from its front
        kp = int(round((t["length"] / 2 + pin[1]) * 1000)) if pin else 1500
        L = hitch + tl - kp
        lines.append(f"  trailer {trailer} {tl} {hitch}")
    lines += [f"  length {L}", f"  mass {mass}", f"  power {power}", f"  tractive {tractive}", f"  max_speed {mms(kmh)}",
              f"  brake {brake}", f"  guide {f} {r}", f"  price {price}", f"  running_cost {run}", f"  capacity {cargo} {cap}",
              "  cab front"] + ([f"  fare {fare}"] if fare else []) + [f"  years {years[0]} {years[1]}", f"  life {life}", f"  reliability {reliability}"] + ([f"  traction {traction}"] if traction else []) + ["end", ""]
    out.append("\n".join(lines))

# Buses: passengers.
vehicle("bus_1910_a", "Ashcombe motor omnibus", "bus_1910_a", (1905, 1934), 18, 30, 5500, 30000, 16000, 1200, 1900, 520, "passengers", 34, "diesel", maker="Ashcombe", successor="bus_1932_dd_a")
vehicle("bus_1932_dd_a", "Tamar double-decker", "bus_1932_dd_a", (1928, 1962), 20, 50, 9000, 75000, 30000, 1600, 3600, 900, "passengers", 56, "diesel", maker="Tamar", successor="bus_1958_dd_a")
vehicle("bus_1958_dd_a", "Corrie double-decker", "bus_1958_dd_a", (1956, 1984), 20, 65, 10500, 110000, 38000, 1900, 5200, 1250, "passengers", 64, "diesel", maker="Corrie", successor="bus_1970_dd_a")
vehicle("bus_1970_dd_a", "Linton rear-engined double-decker", "bus_1970_dd_a", (1968, 2004), 20, 80, 11500, 150000, 42000, 2100, 7000, 1650, "passengers", 74, "diesel", maker="Linton", successor="bus_2000_a")
vehicle("bus_2000_a", "Fenwold low-floor bus", "bus_2000_a", (1995, 0), 18, 90, 12500, 200000, 45000, 2400, 9200, 1900, "passengers", 70, "diesel", maker="Fenwold")
vehicle("pod_2045_a", "Glide autonomous pod", "pod_2045_a", (2040, 0), 15, 60, 1600, 40000, 6000, 3000, 2600, 260, "passengers", 8, "electric", maker="Glide")
# Mail vans.
vehicle("van_1935_mail", "Barlow mail van", "van_1935_a", (1930, 1969), 15, 60, 2000, 25000, 7000, 1800, 1300, 350, "mail", 20, "diesel", maker="Barlow", successor="van_1968_mail")
vehicle("van_1968_mail", "Dunmore mail van", "van_1968_a", (1965, 1999), 15, 90, 2400, 45000, 9000, 2200, 2100, 450, "mail", 30, "diesel", maker="Dunmore", successor="van_2000_mail")
vehicle("van_2000_mail", "Meridian mail van", "van_2000_a", (1995, 0), 15, 110, 3200, 80000, 12000, 2600, 2900, 520, "mail", 40, "diesel", maker="Meridian",
        successor="van_2045_mail" if landed("van_2045_a") else None)
# The new models of docs/design/fleet.md 3.4, each written once its body has landed (never name a mesh the game does not have).
def later(vid, *a, successor=None, **k):
    if landed(a[1]):
        vehicle(vid, *a, successor=successor if successor is None or landed_vehicle(successor) else None, **k)
def landed_vehicle(vid):  # a vehicle of this roster whose body has landed
    return vid in planned and landed(planned[vid])
planned = {"bus_1910_a": "bus_1910_a", "bus_1932_dd_a": "bus_1932_dd_a", "bus_2000_a": "bus_2000_a", "van_1935_mail": "van_1935_a",
           "coach_1988_a": "coach_1988_a", "bus_1925_sd_a": "bus_1925_sd_a"}
later("bus_1850_horse_a", "Horse omnibus", "bus_1850_horse_a", (1850, 1914), 15, 10, 3000, 6000, 3000, 1000, 600, 220, "passengers", 22, None,
      maker="Hobday & Sons", successor="bus_1910_a")
later("van_1850_horse_mail", "Mail cart", "van_1850_horse_a", (1850, 1915), 15, 12, 800, 3000, 1500, 1000, 400, 150, "mail", 8, None,
      maker="Hobday & Sons", successor="van_1912_mail")
planned["van_1912_mail"] = "van_1912_a"
later("van_1912_mail", "Pelham mail van", "van_1912_a", (1912, 1935), 15, 40, 1500, 20000, 7000, 1500, 1500, 300, "mail", 12, "diesel",
      maker="Pelham", successor="van_1935_mail")
later("bus_1914_chara_a", "Ashcombe charabanc", "bus_1914_chara_a", (1913, 1930), 15, 40, 4000, 30000, 14000, 1200, 2200, 500, "passengers", 28, "diesel",
      maker="Ashcombe", duty="coach_road", fare=1100, successor="bus_1925_sd_a")
later("bus_1925_sd_a", "Selwood saloon bus", "bus_1925_sd_a", (1922, 1950), 18, 55, 6000, 45000, 18000, 1500, 2600, 600, "passengers", 30, "diesel",
      maker="Selwood", successor="bus_1932_dd_a")
later("coach_1952_a", "Penrose motor coach", "coach_1952_a", (1950, 1985), 20, 90, 9000, 100000, 30000, 2000, 5500, 1100, "passengers", 41, "diesel",
      maker="Penrose", duty="coach_road", fare=1150, successor="coach_1988_a")
later("coach_1988_a", "Orwell express coach", "coach_1988_a", (1985, 2035), 20, 110, 13000, 260000, 50000, 2400, 12000, 1700, "passengers", 49, "diesel",
      maker="Orwell", duty="coach_road", fare=1150)
later("bus_1998_artic_a", "Fenwold articulated bus", "bus_1998_artic_a", (1998, 2040), 18, 80, 16000, 220000, 50000, 2200, 14000, 2200, "passengers", 100,
      "diesel", trailer="bus_1998_artic_a_rear", maker="Fenwold")
later("bus_2045_a", "Glide driverless bus", "bus_2045_a", (2040, 0), 15, 90, 12000, 250000, 50000, 2400, 15000, 500, "passengers", 60, "electric",
      maker="Glide")
planned["van_2045_mail"] = "van_2045_a"
later("van_2045_mail", "Meridian driverless van", "van_2045_a", (2040, 0), 12, 100, 3000, 90000, 12000, 2600, 6000, 300, "mail", 60, "electric",
      maker="Meridian")
later("bus_2024_ev_a", "Fenwold electric bus", "bus_2024_ev_a", (2024, 0), 15, 90, 13000, 250000, 50000, 2400, 13000, 700, "passengers", 70, "electric",
      maker="Fenwold")
# Lorries: one row per cargo, sharing the art of their generation.
cargo = {"coal": "bulk", "grain": "bulk", "pulp": "bulk", "iron_ore": "bulk", "flour": "piece", "planks": "piece", "paper": "piece",
         "steel": "piece", "goods": "piece", "oil": "liquid", "fuel": "liquid", "wood": "timber"}
cname = {"coal": "coal", "grain": "grain", "pulp": "pulp", "iron_ore": "ore", "flour": "flour", "planks": "timber", "paper": "paper",
         "steel": "steel", "goods": "goods", "oil": "oil tanker", "fuel": "fuel tanker", "wood": "log"}
gens = [  # id, name, asset, trailer, years, life, km/h, mass, power, tractive, brake, price, run, capacity, traction, successor generation
    ("lorry_1850_horse", "Hobday carrier's wagon", "lorry_1850_horse_a", None, (1850, 1920), 15, 8, 3000, 5000, 4000, 800, 500, 180, 3, None, "lorry_1905"),
    ("lorry_1905", "Thornbury steam wagon", "lorry_1905_steam_a", None, (1900, 1934), 20, 20, 9000, 30000, 25000, 900, 1800, 260, 6, "steam", "lorry_1932"),
    ("lorry_1912", "Pelham light lorry", "lorry_1912_a", None, (1912, 1935), 18, 35, 3500, 30000, 12000, 1200, 2000, 380, 3, "diesel", "lorry_1932"),
    ("lorry_1932", "Barlow lorry", "lorry_1932_a", None, (1926, 1970), 20, 50, 9000, 60000, 28000, 1500, 3400, 420, 8, "diesel", "lorry_1972"),
    ("lorry_1948", "Hallam eight-wheeler", "lorry_1948_8w_a", None, (1946, 1975), 20, 50, 14000, 110000, 50000, 1400, 6000, 800, 15, "diesel", "lorry_1972"),
    ("lorry_1962", "Dunmore cab-over lorry", "lorry_1962_a", None, (1960, 1990), 18, 80, 9000, 120000, 40000, 1800, 5000, 700, 10, "diesel", "lorry_1985"),
    ("lorry_1972", "Carrow articulated lorry", "lorry_1972_artic_a", "lorry_1972_artic_a_trailer", (1966, 2004), 18, 80, 32000, 220000, 90000, 1800, 8500, 950, 22, "diesel", "lorry_2000"),
    ("lorry_1985", "Brackley rigid lorry", "lorry_1985_a", None, (1984, 2015), 18, 90, 12000, 180000, 50000, 2000, 7500, 850, 14, "diesel", "lorry_2022"),
    ("lorry_2000", "Meridian articulated lorry", "lorry_2000_artic_a", "lorry_2000_artic_a_trailer", (1995, 0), 18, 90, 40000, 330000, 120000, 2200, 11000, 1150, 30, "diesel", "lorry_2045"),
    # The driverless tractor takes the body trailers; piece goods ride the 2000 curtain-sider (trailers outlive tractors).
    ("lorry_2045", "Meridian driverless lorry", "lorry_2045_a", "lorry_2000_artic_a_trailer", (2040, 0), 15, 100, 40000, 400000, 140000, 2400, 18000, 600, 32, "electric", None),
    ("lorry_2022", "Sorrel electric lorry", "lorry_2022_ev_a", None, (2022, 0), 12, 90, 14000, 250000, 60000, 2200, 14000, 500, 12, "electric", None),
]
gen_landed = {g[0]: landed(g[2]) for g in gens}
# The body each cargo rides in (art-road's cargo bodies, docs/design/fleet.md 3.4): a rigid lorry's whole body, an
# articulated lorry's trailer. Used once its sidecar is in art/export/roadveh/; until then the generation's own body.
rigid_body = {"coal": "tipper", "iron_ore": "tipper", "grain": "bulk", "pulp": "bulk", "oil": "tanker", "fuel": "tanker", "wood": "timber",
              "goods": "box", "flour": "box", "paper": "box"}
trailer_body = {"coal": "tipper", "iron_ore": "tipper", "grain": "bulk", "pulp": "bulk", "oil": "tanker", "fuel": "tanker", "wood": "timber",
                "steel": "flat", "planks": "flat"}
def body_for(gid, asset, trailer, c):
    if trailer:
        b = trailer_body.get(c)
        t = f"{asset[:-2]}_{b}_trailer" if b else None  # lorry_1972_artic_a -> lorry_1972_artic_<body>_trailer
        return asset, (t if t and landed(t) else trailer)
    b = rigid_body.get(c)
    a = f"{asset[:-2]}_{b}_a" if b else None              # lorry_1932_a -> lorry_1932_<body>_a, lorry_1905_steam_a -> lorry_1905_steam_<body>_a
    return (a if a and landed(a) else asset), None
# Each generation's maker (the first word of its name) and the next generation, which "Replace with" offers.
for gid, gname, asset, trailer, years, life, kmh, mass, power, tractive, brake, price, run, cap, traction, nxt in gens:
    if not gen_landed[gid]:
        continue
    nxt = nxt if nxt and gen_landed[nxt] else None
    for c in cargo:
        a, t = body_for(gid, asset, trailer, c)
        vehicle(f"{gid}_{c}", f"{gname} ({cname[c]})", a, years, life, kmh, mass, power, tractive, brake, price, run, c, cap, traction, t,
                maker=gname.split()[0].replace("Hobday", "Hobday & Sons"), successor=f"{nxt}_{c}" if nxt else None)

part = "# ---- road ---- (tools/content/road_roster.py writes this part; docs/core/api.md 20)\n\n" + "\n".join(out) + "# ---- end road ----\n"
if "--write" in sys.argv:  # splice it into content/vehicles.wbveh
    s = open("content/vehicles.wbveh").read()
    a, b = s.index("# ---- road ----"), s.index("# ---- end road ----\n") + len("# ---- end road ----\n")
    open("content/vehicles.wbveh", "w").write(s[:a] + part + s[b:])
else:
    sys.stdout.write(part)
