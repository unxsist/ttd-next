#!/usr/bin/env python3
"""A synthetic large map for measuring: Hollowbrook laid out N x N times, every other copy
mirrored so the land meets at the seams. No railway (the county starts without one). Its towns and industries are copied
with it (named after their copy), so a tiled county has towns of its own (the decades' traffic).

    tools/rail/synth_county.py content/maps/hollowbrook.wbmap out.wbmap [copies=4] [--keep <fraction of objects>]

4 x 4 copies give 256 x 256 tiles with sixteen times Hollowbrook's objects: denser than the
county will be, which is the point. The result is a test map, not content: do not commit it.
"""
import sys


def main():
    src, dst = sys.argv[1], sys.argv[2]
    n = int(sys.argv[3]) if len(sys.argv) > 3 and not sys.argv[3].startswith("--") else 4
    keep = 1.0
    if "--keep" in sys.argv:
        keep = float(sys.argv[sys.argv.index("--keep") + 1])
    lines = open(src).read().split("\n")
    size = next(l for l in lines if l.startswith("size ")).split()
    w, h = int(size[1]), int(size[2])
    assert w == h, "square maps only"
    grids = {}      # name -> rows
    head = {}
    waters, objects, backdrop_head = [], [], None
    towns, industries = [], []
    section = None
    for l in lines:
        if not l or l.startswith("#"):
            continue
        key = l.split()[0]
        if key in ("heights", "ground", "groundvar", "backdropcover"):
            section = key
            grids[section] = []
        elif key == "backdrop":
            section = "backdrop"
            backdrop_head = l.split()
            grids[section] = []
        elif key == "r":
            grids[section].append(l[2:])
        elif key == "water":
            waters.append([int(v) for v in l.split()[1:]])
        elif key == "object":
            objects.append(l.split())
        elif key == "town":
            q = l.split('"')
            towns.append((q[1], [int(v) for v in q[2].split()[:2]]))
        elif key == "industry":
            industries.append(l.split())
        elif key in ("name", "seed", "calendar", "company"):
            head[key] = l
    # Rows run north to south: row 0 is the north edge. Work in "row from the north" throughout.
    W = w * n

    def fold(i, period):      # index into the original along one axis, mirrored every other copy
        k = i % (2 * period)
        return k if k < period else 2 * period - 1 - k

    def fold_corner(i, period):
        k = i % (2 * period)
        return k if k <= period else 2 * period - k

    out = ["wbmap 1", "# Synthetic measuring map: %s laid out %d x %d, mirrored at the seams. Not content." % (src, n, n),
           'name "Synthetic County"', head["seed"], "size %d %d" % (W, W), head["calendar"], head["company"], "", "heights"]
    hrows = [r.split() for r in grids["heights"]]
    for y in range(W + 1):
        out.append("r " + " ".join(hrows[fold_corner(y, h)][fold_corner(x, w)] for x in range(W + 1)))
    out.append("ground")
    for y in range(W):
        row = grids["ground"][fold(y, h)]
        out.append("r " + "".join(row[fold(x, w)] for x in range(W)))
    if "groundvar" in grids:
        out.append("groundvar")
        for y in range(W):
            row = grids["groundvar"][fold(y, h)]
            out.append("r " + "".join(row[2 * fold(x, w): 2 * fold(x, w) + 2] for x in range(W)))
    # Tile and object coordinates have y to the north; copy (cx, cy) counts from the south-west.
    # Copy row cy from the south is mirrored when the grid rows it took were: the grids are folded
    # from the north, so the northernmost copy is unmirrored.
    def mirrored_y(cy):
        return (n - 1 - cy) % 2 == 1

    for cy in range(n):
        for cx in range(n):
            mx, my = cx % 2 == 1, mirrored_y(cy)
            for x0, y0, x1, y1, level in waters:
                ax0, ax1 = (w - 1 - x1, w - 1 - x0) if mx else (x0, x1)
                ay0, ay1 = (h - 1 - y1, h - 1 - y0) if my else (y0, y1)
                out.append("water %d %d %d %d %d" % (cx * w + ax0, cy * h + ay0, cx * w + ax1, cy * h + ay1, level))
    # Towns (a copy's towns are named after it) and industries, mirrored with their copy. Before the objects: a house
    # joins the nearest town.
    footprint = {"colliery": 3, "power_station": 3, "farm": 2, "flour_mill": 2}
    for cy in range(n):
        for cx in range(n):
            mx, my = cx % 2 == 1, mirrored_y(cy)
            for name, (tx, ty) in towns:
                x = w - 1 - tx if mx else tx
                y = h - 1 - ty if my else ty
                out.append('town "%s%s" %d %d' % (name, "" if cx == 0 and cy == 0 else " %d%d" % (cx, cy), cx * w + x, cy * h + y))
    for cy in range(n):
        for cx in range(n):
            mx, my = cx % 2 == 1, mirrored_y(cy)
            for o in industries:
                f = footprint.get(o[1], 1)
                x, y = int(o[2]), int(o[3])
                x = w - x - f if mx else x
                y = h - y - f if my else y
                out.append("industry %s %d %d" % (o[1], cx * w + x, cy * h + y))
    size_mm = w * 8000
    count = 0
    for cy in range(n):
        for cx in range(n):
            mx, my = cx % 2 == 1, mirrored_y(cy)
            for i, o in enumerate(objects):
                if keep < 1.0 and ((i * 2654435761 + cx * 97 + cy * 131) % 1000) >= keep * 1000:
                    continue
                x, y = int(o[2]), int(o[3])
                x = size_mm - x if mx else x
                y = size_mm - y if my else y
                rot = o[4]
                q = int(rot.split("+")[0])
                fine = rot.split("+")[1] if "+" in rot else None
                # A mirror is not a turn: keep what runs along an axis along it, and face the rest the mirrored way.
                if mx != my:
                    q = (4 - q) % 4 if mx else (2 - q) % 4
                elif mx and my:
                    q = (q + 2) % 4
                out.append("object %s %d %d %s %s" % (o[1], cx * size_mm + x, cy * size_mm + y, ("%d+%s" % (q, fine)) if fine else str(q), o[5]))
                count += 1
    # The backdrop: the same rim, pulled apart round the larger map.
    cell, ox, oy, bw, bh = (int(v) for v in backdrop_head[1:6])
    grow = (W - w) * 8000 // cell
    brows = [r.split() for r in grids["backdrop"]]
    crow = grids["backdropcover"]
    inner0 = (-ox) // cell          # first sample inside the map
    def bsrc(i, old):
        return i if i < inner0 else (inner0 + (i - inner0) % max(old - 2 * inner0, 1) if i < inner0 + grow + (old - 2 * inner0) else i - grow)
    out.append("backdrop %d %d %d %d %d" % (cell, ox, oy, bw + grow, bh + grow))
    for y in range(bh + grow):
        out.append("r " + " ".join(brows[bsrc(y, bh)][bsrc(x, bw)] for x in range(bw + grow)))
    out.append("backdropcover")
    for y in range(bh + grow):
        out.append("r " + "".join(crow[bsrc(y, bh)][bsrc(x, bw)] for x in range(bw + grow)))
    out.append("end")
    open(dst, "w").write("\n".join(out) + "\n")
    print("%s: %d x %d tiles, %d objects, %d water rectangles, %d towns, %d industries" % (dst, W, W, count, len(waters) * n * n, len(towns) * n * n, len(industries) * n * n))


if __name__ == "__main__":
    main()
