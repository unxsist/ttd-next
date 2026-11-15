#!/usr/bin/env python3
"""Writes content/roadvehicles.wbveh.part: the road vehicle roster (docs/core/api.md 20), from the
art sidecars in art/export/roadveh/ (lengths, axle positions). Run from the repository root:
    python3 tools/content/road_roster.py > content/vehicles_road.inc
The output is appended to content/vehicles.wbveh between the markers '# ---- road ----'."""
import json, sys

def side(aid):
    return json.load(open(f"art/export/roadveh/{aid}.json"))

def axles(d):
    ys = sorted({w["at"][1] for w in d["parts"] if w.get("kind") == "wheel"})
    L = d["length"]
    return int(round((L / 2 + ys[0]) * 1000)), int(round((L / 2 + ys[-1]) * 1000)), int(round(L * 1000))

# Own names (never real makers'). km/h -> mm/s.
def mms(kmh): return int(round(kmh * 1000 / 3.6))

out = []
def vehicle(vid, name, asset, years, life, kmh, mass, power, tractive, brake, price, run, cargo, cap, traction,
            trailer=None, reliability=880, duty=None, maker=None, successor=None, fare=None):
    d = side(asset)
    f, r, L = axles(d)
    if duty is None: duty = "town_bus" if cargo == "passengers" else ("mail" if cargo == "mail" else "lorry")
    lines = [f"vehicle {vid}", f'  name "{name}"', f"  duty {duty}"] + ([f'  maker "{maker}"'] if maker else []) + \
            ([f"  successor {successor}"] if successor else []) + ["  mode road", "  role coach" if cargo in ("passengers", "mail") else "  role wagon"]
    if asset != vid: lines.append(f"  asset {asset}")
    if trailer:
        t = side(trailer)
        tl = int(round(t["length"] * 1000))
        hitch = r  # the fifth wheel over the tractor's rear axle
        L = hitch + tl - 1500
        lines.append(f"  trailer {trailer} {tl} {hitch}")
    lines += [f"  length {L}", f"  mass {mass}", f"  power {power}", f"  tractive {tractive}", f"  max_speed {mms(kmh)}",
              f"  brake {brake}", f"  guide {f} {r}", f"  price {price}", f"  running_cost {run}", f"  capacity {cargo} {cap}",
              "  cab front"] + ([f"  fare {fare}"] if fare else []) + [f"  years {years[0]} {years[1]}", f"  life {life}", f"  reliability {reliability}", f"  traction {traction}", "end", ""]
    out.append("\n".join(lines))

# Buses: passengers.
vehicle("bus_1910_a", "Ashcombe motor omnibus", "bus_1910_a", (1905, 1934), 18, 30, 5500, 30000, 16000, 1200, 1900, 520, "passengers", 34, "diesel", maker="Ashcombe", successor="bus_1932_dd_a")
vehicle("bus_1932_dd_a", "Tamar double-decker", "bus_1932_dd_a", (1928, 1962), 20, 50, 9000, 75000, 30000, 1600, 3600, 900, "passengers", 56, "diesel", maker="Tamar", successor="bus_1958_dd_a")
vehicle("bus_1958_dd_a", "Corrie double-decker", "bus_1958_dd_a", (1956, 1984), 20, 65, 10500, 110000, 38000, 1900, 5200, 1250, "passengers", 64, "diesel", maker="Corrie", successor="bus_1970_dd_a")
vehicle("bus_1970_dd_a", "Linton rear-engined double-decker", "bus_1970_dd_a", (1968, 2004), 20, 80, 11500, 150000, 42000, 2100, 7000, 1650, "passengers", 74, "diesel", maker="Linton", successor="bus_2000_a")
vehicle("bus_2000_a", "Fenwick low-floor bus", "bus_2000_a", (1995, 0), 18, 90, 12500, 200000, 45000, 2400, 9200, 1900, "passengers", 70, "diesel", maker="Fenwick")
vehicle("pod_2045_a", "Glide autonomous pod", "pod_2045_a", (2040, 0), 15, 60, 1600, 40000, 6000, 3000, 2600, 260, "passengers", 8, "electric", maker="Glide")
# Mail vans.
vehicle("van_1935_mail", "Barlow mail van", "van_1935_a", (1930, 1969), 15, 60, 2000, 25000, 7000, 1800, 1300, 350, "mail", 20, "diesel", maker="Barlow", successor="van_1968_mail")
vehicle("van_1968_mail", "Dunmore mail van", "van_1968_a", (1965, 1999), 15, 90, 2400, 45000, 9000, 2200, 2100, 450, "mail", 30, "diesel", maker="Dunmore", successor="van_2000_mail")
vehicle("van_2000_mail", "Meridian mail van", "van_2000_a", (1995, 0), 15, 110, 3200, 80000, 12000, 2600, 2900, 520, "mail", 40, "diesel", maker="Meridian")
# Lorries: one row per cargo, sharing the art of their generation.
cargo = {"coal": "bulk", "grain": "bulk", "pulp": "bulk", "iron_ore": "bulk", "flour": "piece", "planks": "piece", "paper": "piece",
         "steel": "piece", "goods": "piece", "oil": "liquid", "fuel": "liquid", "wood": "timber"}
cname = {"coal": "coal", "grain": "grain", "pulp": "pulp", "iron_ore": "ore", "flour": "flour", "planks": "timber", "paper": "paper",
         "steel": "steel", "goods": "goods", "oil": "oil tanker", "fuel": "fuel tanker", "wood": "log"}
gens = [  # id, name, asset, trailer, years, life, km/h, mass, power, tractive, brake, price, run, capacity, traction
    ("lorry_1905", "Thornbury steam wagon", "lorry_1905_steam_a", None, (1900, 1934), 20, 20, 9000, 30000, 25000, 900, 1800, 260, 6, "steam"),
    ("lorry_1932", "Barlow lorry", "lorry_1932_a", None, (1926, 1970), 20, 50, 9000, 60000, 28000, 1500, 3400, 420, 8, "diesel"),
    ("lorry_1972", "Carrow articulated lorry", "lorry_1972_artic_a", "lorry_1972_artic_a_trailer", (1966, 2004), 18, 80, 32000, 220000, 90000, 1800, 8500, 950, 22, "diesel"),
    ("lorry_2000", "Meridian articulated lorry", "lorry_2000_artic_a", "lorry_2000_artic_a_trailer", (1995, 0), 18, 90, 40000, 330000, 120000, 2200, 11000, 1150, 30, "diesel"),
]
# Each generation's maker (the first word of its name) and the next generation, which "Replace with" offers.
for g, (gid, gname, asset, trailer, years, life, kmh, mass, power, tractive, brake, price, run, cap, traction) in enumerate(gens):
    nxt = gens[g + 1][0] if g + 1 < len(gens) else None
    for c in cargo:
        vehicle(f"{gid}_{c}", f"{gname} ({cname[c]})", asset, years, life, kmh, mass, power, tractive, brake, price, run, c, cap, traction, trailer,
                maker=gname.split()[0], successor=f"{nxt}_{c}" if nxt else None)

sys.stdout.write("# ---- road ---- (tools/content/road_roster.py writes this part; docs/core/api.md 20)\n\n" + "\n".join(out) + "# ---- end road ----\n")
