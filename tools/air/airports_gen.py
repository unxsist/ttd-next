#!/usr/bin/env python3
"""Writes content/airports.wbdata: the four fixed airport layouts (docs/mechanics/18 4.1).

At rotation 0 the runway runs north-south along the west side of the footprint; a grass
separator, the parallel taxiway, the apron with its stands, and the buildings follow to the
east. Rows are written south first, with run-length counts.
"""
import sys

LAYOUTS = [
    # id, name, year, surface, rw, L, sep, depth, band, stands, spacing, noise side/end, price, objects
    dict(id="airfield", name="Airfield", year=1919, surface="grass", rw=3, L=48, sep=1, depth=4, band=3,
         stands=2, spacing=4, noise=(6, 40), price=9000,
         terminal=("airport_shed_1920_a", 1, 1), hangar=("hangar_1920_a", 2, 2), tower=None,
         windsock="airport_windsock_a"),
    dict(id="airport_1930", name="Airport", year=1932, surface="paved", rw=4, L=100, sep=2, depth=5, band=4,
         stands=4, spacing=5, noise=(10, 90), price=60000,
         terminal=("terminal_1930_a", 3, 2), hangar=("hangar_1930_a", 3, 3), tower=None,
         windsock="airport_windsock_a"),
    dict(id="airport_1960", name="City airport", year=1958, surface="jet", rw=6, L=200, sep=4, depth=6, band=5,
         stands=8, spacing=5, noise=(14, 160), price=320000,
         terminal=("terminal_1960_a", 4, 2), hangar=("hangar_1960_a", 4, 4), tower=("tower_1960_a", 1, 1),
         windsock="airport_windsock_a"),
    dict(id="airport_2000", name="International airport", year=1990, surface="jet", rw=6, L=280, sep=6, depth=9, band=6,
         stands=12, spacing=9, noise=(18, 200), price=900000,
         terminal=("terminal_2000_a", 6, 3), hangar=("hangar_2000_a", 5, 5), tower=("tower_2000_a", 1, 1),
         windsock="airport_windsock_a"),
]


def build(d):
    rw, L, sep, depth, band = d["rw"], d["L"], d["sep"], d["depth"], d["band"]
    W = rw + sep + 1 + depth + band
    H = L + 4
    g = [["." for _ in range(W)] for _ in range(H)]
    ry0 = 2
    for y in range(ry0, ry0 + L):
        for x in range(rw):
            g[y][x] = "R"
    tx = rw + sep  # the parallel taxiway's column
    for y in range(ry0, ry0 + L):
        g[y][tx] = "T"
    # connectors: both ends, and exits about every 24 tiles between
    exits = [ry0, ry0 + L - 1]
    n_mid = (L - 1) // 24
    for k in range(1, n_mid + 1):
        exits.append(ry0 + k * (L - 1) // (n_mid + 1))
    for y in sorted(set(exits)):
        g[y][rw] = "H"
        for x in range(rw + 1, tx):
            g[y][x] = "T"
    # apron: centred on the runway's middle
    ax0 = tx + 1
    span = d["stands"] * d["spacing"]
    ay0 = ry0 + L // 2 - span // 2
    stand_rows = [ay0 + d["spacing"] // 2 + i * d["spacing"] for i in range(d["stands"])]
    for y in range(ay0, ay0 + span):
        for x in range(ax0, ax0 + depth):
            g[y][x] = "A"
    for y in stand_rows:
        g[y][ax0 + depth // 2] = "S"
    # buildings in the band east of the apron, fronts facing west (rot 3): a footprint w x h at
    # rot 0 occupies h in x and w in y.
    bx0 = ax0 + depth
    objects = []

    def place(asset, fw, fh, y0, x0=None):
        ow, oh = fh, fw  # turned to face west
        if x0 is None:
            x0 = bx0
        for yy in range(y0, y0 + oh):
            for xx in range(x0, x0 + ow):
                assert g[yy][xx] == ".", (d["id"], asset, xx, yy, g[yy][xx])
                g[yy][xx] = "B"
        objects.append((asset, x0, y0, ow, oh, 3))

    t = d["terminal"]
    place(t[0], t[1], t[2], ay0 + span // 2 - t[1] // 2)
    hg = d["hangar"]
    hy0 = ay0 + span + 2
    place(hg[0], hg[1], hg[2], hy0)
    # the hangar door: an apron tile in front of it, joined to the taxiway by an apron row
    door_y = hy0 + hg[1] // 2
    for x in range(ax0, bx0):
        g[door_y][x] = "A"
    hangar = (bx0 - 1, door_y)
    if d["tower"]:
        place(d["tower"][0], 1, 1, ay0 - 3, bx0 + band - 2)
    # windsock on the grass separator's side of the far end
    objects.append((d["windsock"], tx + 1, ry0 + L - 6, 1, 1, 0))
    return W, H, g, objects, hangar


def rle(rows):
    out = []
    i = 0
    while i < len(rows):
        j = i
        while j + 1 < len(rows) and rows[j + 1] == rows[i]:
            j += 1
        out.append(f"{j - i + 1} {rows[i]}")
        i = j + 1
    return out


def main():
    lines = ["# Airport layouts (docs/mechanics/18-aircraft-and-airports.md 4.1). Written by tools/air/airports_gen.py.",
             "# At rotation 0 the runway runs north-south. Grid rows from the south; '<count> <row>'.",
             "# R runway, H hold point (taxiway beside the runway), T taxiway, A apron, S stand, B building, . grass.",
             "# object <asset> <x> <y> <w> <h> <rot>: south-west tile, footprint as placed, rotation (front 0 south, 3 west).",
             ""]
    for d in LAYOUTS:
        W, H, g, objects, hangar = build(d)
        lines.append(f'layout {d["id"]} "{d["name"]}" year {d["year"]} surface {d["surface"]} runway 0 2 {d["rw"]} {d["L"]} '
                     f'noise {d["noise"][0]} {d["noise"][1]} price {d["price"]}')
        for o in objects:
            lines.append(f"object {o[0]} {o[1]} {o[2]} {o[3]} {o[4]} {o[5]}")
        lines.append(f"hangar {hangar[0]} {hangar[1]}")
        lines.append(f"grid {W} {H}")
        lines += rle(["".join(r) for r in g])
        lines.append("end")
        lines.append("")
        print(f'{d["id"]}: {W} x {H}', file=sys.stderr)
    sys.stdout.write("\n".join(lines))


main()
