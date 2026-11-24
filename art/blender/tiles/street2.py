"""The second age's street blocks (step 3, second pass): a block is a row of units across the tile, each its own house
or shop: its own width, height (two and a half to three and a half storeys), roof (a ridge along the street, a gable
turned to it, or a parapet), wall (red brick, darker brick, a rendered front), ground floor (a shop with a striped
awning in one of four muted colours, a door with a fanlight, a canted bay), oriels over the shopfronts, stone bands,
sills and quoins, chimney stacks with pots on the party walls, windows on every end wall, back extensions and yards.

Used by houses2.py for house_terrace2_a/_b, house_shop2_a/_b and house_villa2_a (same names and frames: the tile's
centre on the ground, the front towards +X). Built from the town kit (town.py).
"""
import math

import numpy as np

import common as C
import town as TW
import station as STN  # noqa: F401  (st_brick: textured brick in the game)

C.PALETTE.update({
    "aw_red": ((0.56, 0.25, 0.21), 0.85, 0.0),       # awnings: four muted colours with the cream stripe (tw_awning_w)
    "aw_ochre": ((0.70, 0.57, 0.32), 0.85, 0.0),
    "aw_blue": ((0.31, 0.39, 0.47), 0.85, 0.0),
    "tw_awning": ((0.27, 0.44, 0.31), 0.85, 0.0),    # the town kit's green
})
FRONT = TW.FRONT
box, bar, cyl = TW.box, TW.bar, TW.cyl
UP = np.array([0.0, 0.0, 1.0])
GF_SHOP, GF_HOUSE, FH = 3.7, 3.2, 2.95


class Unit:
    def __init__(self, w, floors, ground="door", roof="ridge", wall="st_brick", dormers=0, oriel=False, setback=0.0, depth=6.4, awning="aw_red",
                 quoins=False, pitch=36.0, roof_slot="tw_slate", attic=False, bay_up=False, hood="flat"):
        self.w, self.floors, self.ground, self.roof, self.wall = w, floors, ground, roof, wall
        self.dormers, self.oriel, self.setback, self.depth, self.awning = dormers, oriel, setback, depth, awning
        self.quoins, self.pitch, self.roof_slot, self.attic, self.bay_up, self.hood = quoins, pitch, roof_slot, attic, bay_up, hood

    def gf(self):
        return GF_SHOP if self.ground == "shop" else GF_HOUSE

    def eaves(self):
        return self.gf() + (self.floors - 1) * FH + 0.45


def raised(w, z0):
    """The same wall face, its z measured from z0 (for an oriel on an upper floor)."""
    r = TW.Wall(w.g, (w.o[0], w.o[1]), (w.n[0], w.n[1]), w.L)
    r.o = w.o + UP * z0
    return r


def awning(w, s0, s1, z_top, slot):
    g = w.g
    za, zb, out = z_top - 0.66, z_top - 1.35, 1.6
    n = max(2, int((s1 - s0) / 0.42))
    for k in range(n):
        a = s0 + 0.1 + (s1 - s0 - 0.2) * k / n
        b = s0 + 0.1 + (s1 - s0 - 0.2) * (k + 1) / n
        sl = slot if k % 2 == 0 else "tw_awning_w"
        TW.opoly(g, [w.p(a, za, 0.2), w.p(b, za, 0.2), w.p(b, zb, out), w.p(a, zb, out)], sl, w.n + UP)
        TW.opoly(g, [w.p(a, zb, out), w.p(b, zb, out), w.p(b, zb - 0.22, out + 0.01), w.p(a, zb - 0.22, out + 0.01)], sl, w.n)
    for p in (s0 + 0.15, s1 - 0.15):
        bar(g, w.p(p, za - 0.05, 0.2), w.p(p, zb - 0.02, out - 0.05), 0.04, 0.04, "tw_iron")


def block(g, rng, units, garden=False, turret=False, yard=True):
    """A row of units across the tile from y -8 to +8 (their widths must add up to 16)."""
    y = -8.0
    tops = []
    built = []
    for i, u in enumerate(units):
        ya, yb = y, y + u.w
        y = yb
        x1 = FRONT + u.setback - (2.2 if garden else 0.0)
        x0 = x1 - u.depth
        gf, ze = u.gf(), u.eaves()
        wall = u.wall
        trim = "tw_dressing"
        ws = TW.walls(g, x0, x1, ya, yb, 0, ze, wall)
        f = ws["+x"]
        L = f.L
        TW.bands(ws, ("+x", "-x", "+y", "-y"), 0, 0.45, trim, d=0.03)                               # the plinth
        for k in range(1, u.floors):
            zb = gf + (k - 1) * FH
            TW.bands(ws, ("+x",), zb - 0.08, zb + 0.08, trim, d=0.05)                              # stone string courses
        TW.bands(ws, ("+x", "-x"), ze - 0.32, ze - 0.06, trim, d=0.08)                              # the cornice
        if u.quoins:
            TW.quoins(f, 0.45, ze - 0.32, at_end=True)
            TW.quoins(f, 0.45, ze - 0.32, at_end=False)
        # the ground floor
        if u.ground == "shop":
            TW.shopfront(f, 0.18, L - 0.18, door_at="right" if i % 2 == 0 else "left", z_top=gf, awning=False, rng=rng)
            awning(f, 0.18, L - 0.18, gf, u.awning)
        elif u.ground == "bay":
            sd = L - 0.95 if i % 2 == 0 else 0.95
            sb = L * 0.38 if i % 2 == 0 else L * 0.62
            TW.door(f, sd, dw=1.0, dh=2.3, fan=True, hood=u.hood)
            TW.bay_window(g, f, sb, 0.0, min(2.4, L * 0.48), 2.55, u.roof_slot)
        else:
            sd = L - 1.0 if i % 2 == 0 else 1.0
            TW.door(f, sd, dw=1.05, dh=2.3, fan=True, hood=u.hood)
            for s in ([L * 0.4] if L < 5 else [L * 0.3, L * 0.55]):
                TW.window(f, s if i % 2 == 0 else L - s, 0.95, 1.1, 1.75, panes=(2, 4), head="lintel")
        # the upper floors: tall sashes with stone lintels and sills; an oriel over a shop, or a bay carried up
        nwin = 2 if L < 5.2 else 3
        for k in range(1, u.floors):
            z0 = gf + (k - 1) * FH + 0.5
            hh = 1.75 if k == 1 else 1.5
            for j in range(nwin):
                s = L * (j + 0.5) / nwin
                if (u.oriel or u.bay_up) and k == 1 and j == nwin // 2:
                    TW.bay_window(g, raised(f, z0 - 0.75), s, 0.0, min(2.3, L * 0.45), hh + 0.75 + 0.05, u.roof_slot)
                    continue
                TW.window(f, s, z0, 1.05 if nwin == 2 else 0.95, hh, panes=(2, 4), head="lintel", surround=u.wall == "tw_render",
                          flowers=("tw_flower_r",) if (i + j + k) % 3 == 0 and k == 1 else None, rng=rng)
        # the roof
        if u.roof == "gable":
            z = TW.roof(g, x0, x1, ya, yb, ze, u.pitch + 8, axis="x", ends=("hip", "gable"), over=0.1, og=0.35, slot=u.roof_slot,
                        ridge="tw_ridge_slate", gable_slot=wall, rng=rng)
            zr = z.ridge
            TW.window(f, L / 2, ze + 0.35, 1.0, min(1.4, (zr - ze) - 1.0), panes=(2, 3), head="arch" if wall != "tw_render" else "lintel")
            bar(g, (x1 + 0.38, ya + 0.02, ze - 0.05), (x1 + 0.38, (ya + yb) / 2, zr + 0.05), 0.08, 0.22, trim)   # coped verges
            bar(g, (x1 + 0.38, yb - 0.02, ze - 0.05), (x1 + 0.38, (ya + yb) / 2, zr + 0.05), 0.08, 0.22, trim)
            TW.ico(g, (x1 + 0.38, (ya + yb) / 2, zr + 0.25), 0.18, trim)                                        # a finial
        elif u.roof == "parapet":
            zp = ze + 0.85
            box(g, x1 - 0.32, ya, ze - 0.05, x1, yb, zp, wall)
            box(g, x1 - 0.38, ya - 0.02, zp, x1 + 0.06, yb + 0.02, zp + 0.14, trim)
            for s in (L * 0.25, L * 0.75):                                                           # balusters' panels
                f.rect(s - 0.6, ze + 0.15, s + 0.6, ze + 0.65, 0.0, 0.03, trim)
            z = TW.roof(g, x0, x1 - 0.32, ya, yb, ze, 24, axis="y", ends=("flush", "flush"), over=0.2, og=0.0, slot=u.roof_slot,
                        ridge="tw_ridge_slate", gable_slot=wall, rng=rng)
            zr = z.ridge
        else:
            dorm = [((ya + yb) / 2 + (d - (u.dormers - 1) / 2) * 2.2, -1, 1.3) for d in range(u.dormers)]
            z = TW.roof(g, x0, x1, ya, yb, ze, u.pitch, axis="y", ends=("flush", "flush"), over=0.3, og=0.0, slot=u.roof_slot,
                        ridge="tw_ridge_slate", gable_slot=wall, dormers=dorm, dormer_slot=wall, rng=rng)
            zr = z.ridge
        tops.append(zr)
        built.append((u, x0, x1, ya, yb, ze, zr, ws))
    # chimney stacks with pots on every party wall and at both ends, on the taller side of each wall
    for i in range(len(built) + 1):
        left = built[i - 1] if i > 0 else None
        right = built[i] if i < len(built) else None
        cand = [b for b in (left, right) if b]
        hb = max(cand, key=lambda b: b[6])
        u, x0, x1, ya, yb, ze, zr, _ = hb
        yy = (left[4] if left else right[3])
        yy = min(max(yy, ya + 0.4), yb - 0.4)
        xm = (x0 + x1) / 2 - 0.4
        TW.chimney(g, xm, yy, ze - 0.5, zr + 1.0, w=0.62, d=1.05 if left and right else 0.7, pots=4 if left and right else 2, pot_axis="y", slot=u.wall
                   if u.wall != "tw_render" else "st_brick", rng=rng)
    # end walls and the upper side walls a lower neighbour leaves bare: windows, never a blank wall
    for i, (u, x0, x1, ya, yb, ze, zr, ws) in enumerate(built):
        for side, nb in (("-y", built[i - 1] if i > 0 else None), ("+y", built[i + 1] if i + 1 < len(built) else None)):
            w = ws[side]
            z_from = 0.0 if nb is None else nb[5] + 0.3
            for k in range(u.floors):
                z0 = (u.gf() + (k - 1) * FH + 0.55) if k else 0.95
                if z0 < z_from or z0 + 1.3 > ze - 0.3:
                    continue
                for s in ([w.L * 0.3, w.L * 0.7] if w.L > 5.5 else [w.L * 0.5]):
                    TW.window(w, s, z0, 0.9, 1.3, panes=(2, 3), head="lintel")
            if nb is None:
                TW.quoins(w, 0.45, ze - 0.32, at_end=True)
        # the back: a window a floor, a door
        b = ws["-x"]
        for k in range(u.floors):
            z0 = (u.gf() + (k - 1) * FH + 0.6) if k else 0.95
            TW.window(b, b.L * (0.35 if i % 2 else 0.65), z0, 0.9, 1.25, panes=(2, 2), head="lintel")
        b.rect(b.L * (0.75 if i % 2 else 0.2) - 0.45, 0, b.L * (0.75 if i % 2 else 0.2) + 0.45, 2.1, 0, 0.04, "tw_door")
    if turret:
        u, x0, x1, ya, yb, ze, zr, ws = built[-1]
        tx, ty, r = x1 - 0.85, yb - 1.62, 1.35
        g.lathe([(r, 0.0), (r, ze + 1.4)], u.wall, axis="z", center=(tx, ty, 0), n=16, cap0=False, cap1=False)
        for z in (u.gf(), u.gf() + FH, ze):
            g.lathe([(r + 0.06, z - 0.08), (r + 0.06, z + 0.08)], "tw_dressing", axis="z", center=(tx, ty, 0), n=16, cap0=False, cap1=False, smooth=False)
        for k in range(1, u.floors + 1):
            z0 = u.gf() + (k - 1) * FH + 0.5
            for a in (0.0, math.pi / 2, math.pi / 4):
                c, s = math.cos(a), math.sin(a)
                box(g, tx + c * (r + 0.01) - 0.06, ty + s * (r + 0.01) - 0.06, z0, tx + c * (r + 0.02) + 0.06, ty + s * (r + 0.02) + 0.06, z0 + 1.4, "tw_glass")
                box(g, tx + c * (r + 0.02) - 0.08, ty + s * (r + 0.02) - 0.08, z0 - 0.12, tx + c * (r + 0.05) + 0.08, ty + s * (r + 0.05) + 0.08, z0, "tw_dressing")
        g.lathe([(r + 0.22, ze + 1.4), (r + 0.22, ze + 1.55), (0.15, ze + 4.6), (0.04, ze + 5.2)], "tw_slate", axis="z", center=(tx, ty, 0), n=16, cap0=True,
                cap1=False, smooth=False)
        TW.ico(g, (tx, ty, ze + 5.25), 0.12, "tw_gold")
    # the front: a pavement, or gardens with a dwarf wall, railings and paths
    xf = max(b[2] for b in built)
    if garden:
        TW.ground_slab(g, 7.0, -7.95, 7.95, 7.95, 0.06, "tw_flags")
        gaps = []
        for (u, x0, x1, ya, yb, ze, zr, ws) in built:
            yd = yb - 1.0 if (ya + 8) % 2 < 1 else ya + 1.0
            gaps.append((yd + 8 - 0.6, yd + 8 + 0.6))
            TW.path(g, x1 + 0.3, yd - 0.55, 6.9, yd + 0.55, "tw_flags")
            TW.shrub(g, 6.3, (ya + yb) / 2, 0.55, rng, flowers="tw_flower_r" if ya < 0 else "tw_flower_p")
            TW.flower_border(g, x1 + 1.0, ya + 0.6, x1 + 1.4, ya + u.w * 0.4, rng)
        TW.low_wall(g, (6.95, -7.9), (6.95, 7.9), h=0.5, t=0.3, slot="st_brick", coping="tw_dressing", gaps=gaps)
        TW.railings(g, (6.95, -7.9), (6.95, 7.9), gaps=gaps)
    else:
        TW.ground_slab(g, xf, -7.95, 7.95, 7.95, 0.06, "tw_flags")
        for (u, x0, x1, ya, yb, ze, zr, ws) in built:
            if x1 < xf - 0.05:
                TW.ground_slab(g, x1, ya, xf, yb, 0.06, "tw_flags")
        for k, yy in enumerate((-7.2, 1.0, 7.2)):
            if k == 1:
                TW.street_lamp(g, 7.6, yy, h=3.6)
    # the backs: an outrigger with a lean-to per unit, yard walls between, a privy, washing, barrels
    if yard:
        xb = min(b[1] for b in built)
        for i, (u, x0, x1, ya, yb, ze, zr, ws) in enumerate(built):
            ey0, ey1 = (ya + 0.35, ya + 0.35 + u.w * 0.45) if i % 2 == 0 else (yb - 0.35 - u.w * 0.45, yb - 0.35)
            ex0 = x0 - 2.9
            ew = TW.walls(g, ex0, x0, ey0, ey1, 0, 2.8, u.wall if u.wall != "tw_render" else "st_brick", skip=("+x",))
            TW.window(ew["-x"], ew["-x"].L / 2, 0.9, 0.8, 0.9, panes=(2, 2), head=None)
            TW.lean_to(g, ex0, x0, ey0, ey1, 2.8, 3.7, "-x", "tw_slate", over=0.15, thick=0.1)
            for yy, sg in ((ey0, -1), (ey1, 1)):
                TW.opoly(g, [(ex0, yy, 2.8), (x0, yy, 2.8), (x0, yy, 3.7)], u.wall if u.wall != "tw_render" else "st_brick", np.array([0, sg, 0.0]))
            TW.chimney(g, ex0 + 0.6, (ey0 + ey1) / 2, 2.7, 4.5, w=0.5, d=0.5, pots=1, rng=rng)
            if i > 0:
                TW.low_wall(g, (-7.7, ya), (x0, ya), h=1.7, t=0.25, slot="tw_brick", coping="tw_brick_dark")
            py = (yb - 1.6) if i % 2 == 0 else (ya + 0.3)
            TW.shed(g, -7.6, py, -6.2, py + 1.3, 2.0, door_side="+x", wall="tw_brick", roof_slot="tw_slate", slope_to="-x")
            if i % 2 == 1:
                TW.washing(g, (-6.6, ya + 0.6), (ex0 - 0.3, ya + 0.6), rng)
            else:
                TW.barrel(g, x0 - 3.3, (ya + yb) / 2, 0.8, 0.28)
            if i % 2 == 0:
                TW.ground_slab(g, -7.7, ya + 0.05, xb, yb - 0.05, 0.03, "tw_setts")
        TW.low_wall(g, (-7.75, -7.95), (-7.75, 7.95), h=1.7, t=0.25, slot="tw_brick", coping="tw_brick_dark")
    return built
