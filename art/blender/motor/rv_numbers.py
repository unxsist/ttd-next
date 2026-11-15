"""The numbers the road movement needs (roads-engine, 2026-11-15) and each vehicle's colours, added to a road vehicle's sidecar.

Pure Python (no bpy): roadveh_build.py calls extend() on every export; run it on its own to bring the sidecars already in
art/export/roadveh/ up to date without a rebuild:

    python3 art/blender/motor/rv_numbers.py            # from the repository root

Fields (metres, asset space: nose at -Y, +Y is the rear, z up from the ground at rest):
  axles               [{"y", "radius", "track", "steer", "dual"}] front to back (extra to the per-wheel parts)
  rear_axle_y         the middle of the rear axle group: the bicycle model's rear pivot
  overhang_front      nose to the front axle;  overhang_rear: the rear axle group's middle to the tail
  max_steer_deg       the front wheels' real lock (mean of both wheels);  turn_radius_m: the outer front wheel's path at full lock
  roll_z              the body's roll pivot above the ground
  kingpin, trailer_max_angle_deg     an articulated trailer: its pin (= its hitch) and the jackknife limit
  joint, joint_max_deg               the leading car of an articulated tram or bus: its joint (= its hitch)
  paint_slots, palette                the slots tinted per vehicle and the colours they take, by year (sRGB 0-255):
      [{"from", "to", "weight", "pair": [[r, g, b], [r, g, b]]}]   pair[k] tints paint_slots[k]; one colour = one tone
"""
import glob
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
EXPORT = os.path.join(HERE, "..", "..", "export", "roadveh")


def H(h):
    """sRGB 0-255, held inside the albedo limits of docs/art/colour.md (#161616 to #EBEBEB): authored clean, the recipe ages it."""
    h = h.lstrip("#")
    return [min(max(int(h[i:i + 2], 16), 0x16), 0xEB) for i in (0, 2, 4)]


def P(fr, to, w, *cols):
    return {"from": fr, "to": to, "weight": w, "pair": [H(c) for c in cols]}


# ------------------------------------------------------------------ colour, by decade (honest paint, as a good camera records it)
# Cars: (from, to, weight, body [, second tone: wings, roof or lower body where the car has the slot])
CARS = [
    # Edwardian and the 1920s: dark coach colours, black wings and leather; the odd bright tourer
    P(1890, 1932, 3.0, "#1c1d1f", "#151516"), P(1890, 1932, 1.6, "#3b1e22", "#151516"), P(1890, 1932, 1.4, "#22362a", "#151516"),
    P(1890, 1932, 1.0, "#22293f", "#151516"), P(1890, 1932, 0.6, "#5a4630", "#151516"), P(1900, 1932, 0.5, "#7a2a22", "#151516"),
    P(1900, 1932, 0.4, "#c9b98e", "#2a2620"), P(1910, 1932, 0.4, "#2f4f6f", "#151516"),
    # the 1930s and the war: black, maroon, green, navy, two-tone browns and creams on the better cars
    P(1930, 1952, 3.0, "#18191b", "#18191b"), P(1930, 1952, 1.4, "#4a1f26", "#18191b"), P(1930, 1952, 1.2, "#25402f", "#18191b"),
    P(1930, 1952, 1.0, "#1f2a44", "#18191b"), P(1930, 1952, 0.8, "#6b5a44", "#3a2a22"), P(1930, 1952, 0.6, "#d8ccaa", "#5a2a24"),
    P(1932, 1952, 0.5, "#5f6f78", "#2a2c30"), P(1934, 1952, 0.4, "#8a2b26", "#1a1a1a"),
    # the 1950s: two-tones and pastels
    P(1948, 1966, 1.4, "#e7dfc8", "#7a2230"), P(1948, 1966, 1.2, "#9cbcc4", "#ece7da"), P(1948, 1966, 1.0, "#9fae8a", "#e6dfc8"),
    P(1948, 1966, 1.0, "#8a8f94", "#a8302a"), P(1948, 1966, 1.2, "#1b1c1e", "#1b1c1e"), P(1948, 1966, 0.8, "#2f4f3f", "#e2dcc6"),
    P(1950, 1966, 0.8, "#b8452f", "#efe8d6"), P(1950, 1966, 0.7, "#24345a", "#d9d4c4"), P(1952, 1966, 0.6, "#d9b84a", "#efe8d6"),
    # the 1960s and 1970s, the most colourful decades on the road (colour.md 4): white, beige, mustard, orange, brown, light blue,
    # red, bottle green, avocado
    P(1962, 1984, 1.4, "#e8e6de"), P(1962, 1984, 1.0, "#cdbb8f"), P(1964, 1984, 1.1, "#c99a2e"), P(1966, 1984, 1.1, "#d2662a"),
    P(1966, 1984, 0.9, "#6b4a2e"), P(1966, 1984, 0.8, "#7e8a3a"), P(1962, 1984, 1.0, "#8fb3cf"), P(1962, 1984, 1.2, "#b8312a"),
    P(1962, 1980, 0.8, "#2f4c3a"), P(1962, 1980, 0.6, "#2f4f7f"), P(1968, 1984, 0.6, "#8a5a2a"), P(1962, 1976, 0.5, "#e2c23a"),
    P(1970, 1984, 0.5, "#2f7f86"),
    # the 1980s: red, white, silver, dark blue, maroon, beige, black
    P(1980, 1996, 1.4, "#b02a26"), P(1980, 1996, 1.3, "#eceae4"), P(1980, 1996, 1.2, "#a9adb1"), P(1980, 1996, 1.0, "#22325a"),
    P(1980, 1996, 0.8, "#5a1f2a"), P(1980, 1996, 0.6, "#cfc3a4"), P(1980, 1996, 0.7, "#1c1d1f"), P(1982, 1996, 0.5, "#3f6f9f"),
    # the 1990s: dark green, teal, purple-blue, red, silver, white
    P(1992, 2008, 1.1, "#1f4a3a"), P(1992, 2008, 0.8, "#1f5f6a"), P(1992, 2008, 0.6, "#3a3a6a"), P(1992, 2008, 1.2, "#a8262a"),
    P(1992, 2010, 1.4, "#b4b8bb"), P(1992, 2010, 1.0, "#e8e8e4"), P(1992, 2010, 0.9, "#1f3460"), P(1992, 2008, 0.6, "#1c1d1f"),
    P(1994, 2008, 0.4, "#d8b23a"),
    # the 2000s to 2020s: silver, grey, black, white, dark blue, red, and the bright small cars
    P(2005, 2035, 1.6, "#a8acaf"), P(2005, 2035, 1.4, "#5b5f63"), P(2005, 2035, 1.4, "#1a1b1d"), P(2005, 2035, 1.5, "#eceae6"),
    P(2005, 2035, 0.8, "#24345e"), P(2005, 2035, 0.9, "#a51f22"), P(2008, 2035, 0.4, "#2f7fb0"), P(2008, 2035, 0.35, "#e07a1f"),
    P(2010, 2035, 0.4, "#6b7f8a"), P(2012, 2035, 0.3, "#3f6f4a"),
    # the Quiet: pale, warm and soft colours, white and stone, a few strong ones
    P(2030, 2100, 1.4, "#ecebe6"), P(2030, 2100, 1.0, "#c9cbc6"), P(2030, 2100, 0.8, "#a9b8a4"), P(2030, 2100, 0.8, "#dcd3c2"),
    P(2030, 2100, 0.6, "#8fb0c4"), P(2030, 2100, 0.5, "#c8735a"), P(2030, 2100, 0.4, "#2a3a34"), P(2030, 2100, 0.3, "#e0b84a"),
]

PODS = [P(2035, 2100, 1.4, "#ecebe6", "#2a2c2e"), P(2035, 2100, 1.0, "#c9cbc6", "#2a2c2e"), P(2035, 2100, 0.8, "#b9c8b0", "#2a2c2e"),
        P(2035, 2100, 0.6, "#dcd3c2", "#2a2c2e"), P(2035, 2100, 0.5, "#9fbccc", "#2a2c2e"), P(2035, 2100, 0.4, "#d88a6a", "#2a2c2e")]

# Buses: municipal and company liveries (main colour, relief band)
BUSES = [
    P(1900, 1940, 1.4, "#5a1a22", "#e2d6b4"), P(1900, 1960, 1.2, "#22492f", "#e2d6b4"), P(1900, 1975, 1.4, "#9a1f1c", "#e8dcc0"),
    P(1910, 1975, 0.8, "#1f3a64", "#e2d8bc"), P(1920, 1970, 0.6, "#7a2a1f", "#e8dcc0"), P(1925, 1970, 0.5, "#2a6a5a", "#e8e0c8"),
    P(1950, 1990, 0.8, "#2f6b3a", "#efe8d6"), P(1955, 1990, 0.7, "#c4a03a", "#5a1f1c"), P(1960, 1995, 0.6, "#3a5f9a", "#ece8dc"),
    P(1968, 1995, 0.9, "#d06a1f", "#efece4"), P(1968, 1995, 0.8, "#4a8a3a", "#efece4"), P(1968, 1995, 0.8, "#b02a24", "#efece4"),
    P(1972, 1995, 0.5, "#e2c23a", "#2a5a8a"), P(1990, 2035, 1.0, "#c82a2a", "#eceae6"), P(1990, 2035, 0.9, "#1f4f9f", "#eceae6"),
    P(1990, 2035, 0.8, "#2f8a4a", "#e0d23a"), P(1990, 2035, 0.7, "#7a2a6a", "#eceae6"), P(1995, 2035, 0.6, "#e07a1f", "#2a2c30"),
    P(1995, 2035, 0.6, "#1f8a8a", "#eceae6"), P(2030, 2100, 1.0, "#eceae6", "#3f8a6a"), P(2030, 2100, 0.8, "#eceae6", "#d0704a"),
    P(2030, 2100, 0.7, "#2a3a44", "#a9c8b0"),
]

# Lorries and vans: hauliers' and tradesmen's colours (cab or body, chassis and wings)
LORRIES = [
    P(1895, 1940, 1.2, "#22422f", "#7a1f1c"), P(1895, 1940, 1.0, "#4a1f22", "#1c1c1c"), P(1895, 1940, 0.9, "#1f2a44", "#7a1f1c"),
    P(1895, 1940, 0.7, "#5a4630", "#1c1c1c"), P(1895, 1940, 0.5, "#6a6e60", "#7a1f1c"), P(1905, 1940, 0.5, "#8a6a2a", "#1c1c1c"),
    P(1928, 1965, 1.2, "#2a4f36", "#1c1c1c"), P(1928, 1965, 1.0, "#7a1f1f", "#1c1c1c"), P(1928, 1965, 0.9, "#24345a", "#1c1c1c"),
    P(1928, 1965, 0.6, "#6b5a44", "#1c1c1c"), P(1928, 1965, 0.6, "#c8a24a", "#1c1c1c"), P(1935, 1965, 0.5, "#8a8f86", "#7a1f1c"),
    P(1960, 1995, 1.2, "#b02a24", "#1c1c1c"), P(1960, 1995, 1.0, "#2a4f8a", "#1c1c1c"), P(1960, 1995, 1.0, "#ece8dc", "#1c1c1c"),
    P(1960, 1995, 0.8, "#d06a1f", "#1c1c1c"), P(1960, 1995, 0.7, "#e2c23a", "#1c1c1c"), P(1960, 1995, 0.7, "#2f6b3a", "#1c1c1c"),
    P(1966, 1995, 0.5, "#6b4a33", "#1c1c1c"), P(1990, 2035, 2.0, "#eceae6", "#2a2c30"), P(1990, 2035, 0.9, "#a8262a", "#2a2c30"),
    P(1990, 2035, 0.8, "#1f3f7a", "#2a2c30"), P(1990, 2035, 0.6, "#2f6b3f", "#2a2c30"), P(1990, 2035, 0.6, "#a9adb1", "#2a2c30"),
    P(1995, 2035, 0.5, "#1c1d1f", "#2a2c30"), P(1995, 2035, 0.4, "#e07a1f", "#2a2c30"), P(2030, 2100, 1.4, "#eceae6", "#3a3c3e"),
    P(2030, 2100, 0.8, "#c9cbc6", "#3a3c3e"), P(2030, 2100, 0.6, "#3f6a5a", "#3a3c3e"),
]

TRAMS = [P(1895, 1960, 1.4, "#6a1a22", "#e2d6b4"), P(1895, 1960, 1.0, "#22492f", "#e2d6b4"), P(1900, 1960, 0.8, "#1f3a64", "#e2d8bc"),
         P(1990, 2100, 1.0, "#eceae6", "#c82a2a"), P(1990, 2100, 0.8, "#eceae6", "#1f6f9f"), P(1990, 2100, 0.7, "#eceae6", "#3f8a4a")]

# Real lock (mean of both front wheels) by kind
LOCK = {"car": 34.0, "van": 36.0, "bus": 38.0, "lorry": 38.0, "pod": 40.0, "tram": 0.0, "steam": 32.0}


def kind_of(vid):
    if vid.startswith("lorry_1905_steam"):
        return "steam"
    for k in ("car", "van", "bus", "lorry", "pod", "tram"):
        if vid.startswith(k + "_"):
            return k
    return "car"


def palette_for(vid, slots):
    k = kind_of(vid)
    pal = {"car": CARS, "pod": PODS, "bus": BUSES, "tram": TRAMS}.get(k, LORRIES)
    if k == "van":
        pal = LORRIES
    if len(slots) < 2:          # one tinted slot: one colour per entry
        pal = [dict(e, pair=e["pair"][:1]) for e in pal]
    return pal


def extend(d):
    """Adds the movement numbers and the palette to a sidecar dict (in place) and returns it."""
    vid = d["id"]
    if vid.startswith("wheel_") or "_load" in vid or "_sign_" in vid or d.get("part_of") or d.get("category") != "roadveh" or not d.get("length"):
        return d
    k = kind_of(vid)
    L = d["length"]
    wheels = [p for p in d.get("parts", []) if p.get("kind") == "wheel"]
    by_y = {}
    for w in wheels:
        y = round(w["at"][1], 4)
        e = by_y.setdefault(y, {"y": y, "radius": w["radius"], "xs": [], "steer": bool(w.get("steer")), "dual": "dual" in w["mesh"]})
        e["xs"].append(w["at"][0])
    axles = []
    for y in sorted(by_y):
        e = by_y[y]
        axles.append({"y": e["y"], "radius": round(e["radius"], 4), "track": round(max(e["xs"]) - min(e["xs"]), 4), "steer": e["steer"], "dual": e["dual"]})
    lo_y = d.get("bounds", {}).get("min", [0, -L / 2, 0])[1]
    hi_y = d.get("bounds", {}).get("max", [0, L / 2, 0])[1]
    if axles:
        d["axles"] = axles
        rear = [a for a in axles if not a["steer"]] or axles[-1:]
        if any(a["steer"] for a in axles):
            rear = [a for a in axles if not a["steer"]] or axles[-1:]
        ry = (rear[0]["y"] + rear[-1]["y"]) / 2
        d["rear_axle_y"] = round(ry, 4)
        d["overhang_front"] = round(axles[0]["y"] - lo_y, 4)
        d["overhang_rear"] = round(hi_y - ry, 4)
        steer = [a for a in axles if a["steer"]]
        if steer and LOCK[k] > 0:
            wb = ry - steer[0]["y"]
            lock = LOCK[k]
            tr = steer[0]["track"]
            r_rear = wb / math.tan(math.radians(lock))
            d["max_steer_deg"] = lock
            d["turn_radius_m"] = round(math.hypot(r_rear + tr / 2 + 0.1, wb), 3)
            d["wheelbase"] = round(wb, 4)
    h = d.get("height") or (d.get("bounds", {}).get("max", [0, 0, 1.5])[2])
    d["roll_z"] = round(min(0.35 * h, 1.1), 3)
    an = d.get("anchors", {})
    if vid.endswith("_trailer") and "hitch" in an:
        d["kingpin"] = an["hitch"]
        d["trailer_max_angle_deg"] = 75.0
    if vid.startswith("tram_") and not vid.endswith("_rear") and "hitch" in an:
        d["joint"] = an["hitch"]
        d["joint_max_deg"] = 32.0
    if vid.startswith("tram_") and vid.endswith("_rear") and "hitch" in an:
        d["joint"] = an["hitch"]
    mats = d.get("materials", [])
    slots = d.get("paint_slots") or [s for s in ("m_car_paint", "m_bus_paint", "m_lorry_paint") if s in mats][:1]
    for second in ("m_car_paint2", "m_bus_paint2", "m_lorry_paint2"):
        if second in mats and second not in slots:
            slots.append(second)
    if slots:
        d["paint_slots"] = slots
        d["paint_slot"] = slots[0]
        d["palette"] = palette_for(vid, slots)
    return d


def main():
    n = 0
    for f in sorted(glob.glob(os.path.join(EXPORT, "*.json"))):
        d = json.load(open(f))
        before = json.dumps(d, sort_keys=True)
        extend(d)
        if json.dumps(d, sort_keys=True) != before:
            with open(f, "w") as fh:
                json.dump(d, fh, indent=1)
                fh.write("\n")
            n += 1
    print(f"rv_numbers: {n} sidecars updated")


if __name__ == "__main__":
    main()
