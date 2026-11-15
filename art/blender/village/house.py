"""The house kit: one parametric builder, a family of homes.

build_house(seed, **params) returns (Geo, info). Every house is the same recipe with different answers: a brick, plaster,
stone or timber-framed body; a tiled roof whose shape, pitch, colour and direction are chosen on purpose (the village is read
by its roofs); sash or casement windows with glass and curtains; a panelled door with steps; chimneys with pots; rainwater
goods; and a small front garden inside the footprint. HOUSES holds the parameter sets of the exported family.

Street side is -Y. Units are metres. z = 0 is the ground; walls go 15 cm into it.
"""
import math
import random

import numpy as np

import mats
import parts as pt
import roof as rf
import vg

Z = np.array([0.0, 0.0, 1.0])

DEFAULTS = dict(
    w=5.8, d=4.75, x=0.0, y_front=-1.75, floor=0.17, storeys=1, h_ground=2.6, h_upper=2.45, knee=0.9,
    wall="m_brick_red", wall_tint=(1.0, 1.0, 1.0), upper=None, plinth=0.8, plinth_h=0.42, plinth_band=None, quoins=None, string=None, cornice=None,
    roof="clay", roof_tint=(1.0, 1.0, 1.0), pitch=48.0, axis="x", hip=(0.0, 0.0), verge="barge", verge_oh=0.22, eave_oh=0.32, trim=None, sag=0.05,
    party=False,
    ground=("w", "d", "w"), upper_cols=(), gable_win=True,
    win=dict(kind="sash", panes=(2, 2), w=0.92, h=1.4, head="stone"), win_up=None, sill_h=0.85, shutters=None, flowerboxes=0.5, win_col=None, stone=None,
    door=dict(), side_windows=1, back=True,
    chimneys=(dict(pos="left"),), dormers=(), bay=None, porch=None, jetty=0.0, timber=None, wing=None,
    garden=dict(kind="picket"), plot=(7.0, 7.0), climbers=(), extra=None,
    age=0.5, barrel=False, ladder=None, ties=(), patches=(), woodpile=None,
)


def _cols(L, n, margin=0.3):
    return [margin + (L - 2 * margin) * (i + 0.5) / n for i in range(n)]


def build_house(seed=0, **params):
    P = dict(DEFAULTS)
    P.update(params)
    rng = random.Random(seed)
    g = vg.Geo(seed)
    g.era = P.get("era")      # paint schemes (docs/art/town-colour.md): doors and joinery repaint per instance
    age = float(P["age"])
    trim = P["trim"] or mats.WHITE
    stone = P["stone"] or mats.STONE
    win_col = P["win_col"] or trim
    w, d = P["w"], P["d"]
    x0, x1 = P["x"] - w / 2, P["x"] + w / 2
    y0 = P["y_front"]
    y1 = y0 + d
    zf = P["floor"]
    z1 = zf + P["h_ground"]
    two = P["storeys"] >= 2
    z_plate = z1 + (P["h_upper"] if two else P["knee"])
    party = P["party"]
    axis = P["axis"]
    jet = P["jetty"]
    uvo = (rng.uniform(0, 2.4), rng.choice((0.0, 0.03, 0.06)))

    # ------------------------------------------------------------ roof pieces
    vk = None if party else P["verge"]
    vo = 0.0 if party else P["verge_oh"]
    bx0, bx1, by0 = x0, x1, y0
    if jet:
        bx0, bx1, by0 = x0 - (0.0 if party else jet * 0.0), x1, y0 - jet
    main = rf.ridge_piece(bx0, bx1, by0, y1, z_plate, P["pitch"], axis, P["hip"], oh=P["eave_oh"], verge=(vo, vo), verge_kind=(vk, vk), sag=P["sag"], seed=seed)
    main.barge_col = trim
    main.sag = P["sag"] * (0.5 + 1.5 * age)
    main.story = dict(new=0.015 + 0.09 * age, slip=0.05 * max(age - 0.3, 0.0), missing=1 if age > 0.7 else 0, patch=age > 0.5 and rng.random() < 0.7)
    if party:
        main.gutter_ext = 0.0
        main.ridge_ext = (0.0, 0.0)
    pieces = [main]
    sty = rf.style(P["roof"], P["roof_tint"], **(P.get("roof_style") or {}))
    shells = []      # (shell, mat_fn, clip, zsplit, walls, uvoff)
    openings = []    # (shell, frame, kind, opts)

    wall_slot, wall_tint = P["wall"], tuple(P["wall_tint"])
    if wall_slot.startswith("m_plaster"):
        wall_tint = (1.0, 1.0, 1.0)      # the photographed plaster is its own colour; old tints were for a white swatch
    plinth_top = zf + P["plinth_h"] - 0.17 if P["plinth"] else None

    def mat_fn(k, s, z):
        if P["plinth"] and z < plinth_top:
            return (wall_slot, tuple(c * P["plinth"] for c in wall_tint))
        if P["upper"] and z > z1:
            return P["upper"]
        return (wall_slot, wall_tint)

    zsplit = [z_plate] + ([plinth_top] if plinth_top else []) + ([z1] if (P["upper"] or jet) else [])

    # ------------------------------------------------------------ bodies
    if jet:
        sh_g = pt.Shell(x0, y0, x1, y1, -0.15, z1)
        sh_u = pt.Shell(bx0, by0, bx1, y1, z1, main.z_ridge)
        shells.append((sh_g, mat_fn, (), [plinth_top] if plinth_top else [], (0, 1, 2, 3), uvo))
        shells.append((sh_u, mat_fn, main.wall_clip(), [z_plate], (0, 1, 2, 3), uvo))
    else:
        sh_g = sh_u = pt.Shell(x0, y0, x1, y1, -0.15, main.z_ridge)
        shells.append((sh_g, mat_fn, main.wall_clip(), zsplit, (0, 1, 2, 3), uvo))

    wing = P["wing"]
    sh_w = None
    if wing:
        wz = wing.get("z_plate", z_plate)
        wp = rf.ridge_piece(wing["x0"], wing["x1"], wing["y0"], wing["y1"], wz, wing.get("pitch", P["pitch"]), "y", (wing.get("hip", 0.0), 0.0), oh=P["eave_oh"],
                            verge=(P["verge_oh"], 0.0), verge_kind=(P["verge"], None), sag=0.03, seed=seed + 5)
        wp.barge_col = trim
        wp.story = dict(new=0.015 + 0.09 * age, slip=0.04 * max(age - 0.3, 0.0), missing=0, patch=False)
        if wing.get("roof"):
            wp.style = rf.style(wing["roof"], wing.get("roof_tint", (1, 1, 1)), **(P.get("roof_style") or {}))
        pieces.append(wp)
        sh_w = pt.Shell(wing["x0"], wing["y0"], wing["x1"], wing["y1"], -0.15, wp.z_ridge)
        shells.append((sh_w, mat_fn, wp.wall_clip(), zsplit + [wz], (0, 1, 3), (uvo[0] + 1.1, uvo[1])))

    # ------------------------------------------------------------ windows and doors
    W = dict(DEFAULTS["win"])
    W.update(P["win"])
    WU = dict(W)
    WU["h"] = min(W["h"], 1.28)
    WU.update(P["win_up"] or {})
    D = dict(w=0.95, h=2.02, col="green", panels=4, fanlight=0.0, hood=None, steps=None)
    D.update(P["door"])
    steps = D["steps"] if D["steps"] is not None else max(1, int(round(zf / 0.17)))
    door_xs = []
    box_p = P["flowerboxes"]

    def add_win(shell, wall, s, z, spec, flower=False, shut=True, **over):
        o = dict(spec)
        o.update(over)
        fr = shell.opening(wall, s, o["w"], z, o["h"])
        openings.append((fr, "win", dict(w=o["w"], h=o["h"], kind=o.get("kind", "sash"), panes=o.get("panes", (2, 2)), head=o.get("head", "stone"),
                                         shutters=(P["shutters"] if shut else None) if o.get("kind", "sash") != "fixed" else None, flowerbox=flower, col=o.get("col", win_col),
                                         sill_col=stone, brick=o.get("brick"), worn=max(0.0, (age - 0.5) * 2.0), wall=wall, zrel=z - zf)))

    def add_door(shell, wall, s, spec, front=True):
        o = dict(spec)
        hh = o["h"] + o["fanlight"]
        fr = shell.opening(wall, s, o["w"], zf, hh, reveal=0.1)
        col = mats.DOOR[o["col"]] if isinstance(o["col"], str) else o["col"]
        nd = sum(1 for q in openings if q[1] == "door" and q[2].get("anchor"))
        openings.append((fr, "door", dict(w=o["w"], h=o["h"], col=col, panels=o["panels"], fanlight=o["fanlight"], hood=o["hood"] if front else None, steps=steps,
                                          planks=o.get("planks", False), head=o.get("head", W.get("head")), stone=stone,
                                          anchor=(("door" if nd == 0 else "door_" + "abcdef"[nd]) if front else None))))

    def facade(shell, wall, cols, z, spec, ground):
        L = shell.wall_len(wall)
        n = len(cols)
        xs = _cols(L, n, margin=0.2 if n >= 4 else 0.3)
        for c, s in zip(cols, xs):
            if isinstance(c, dict):
                s = c.get("s", s)
                kind = c.get("k", "w")
                c2 = c
            else:
                kind, c2 = c, {}
            if kind == "w":
                over = {k: v for k, v in c2.items() if k not in ("s", "k", "dz", "flower")}
                add_win(shell, wall, s, z + c2.get("dz", 0.0), spec, flower=c2.get("flower", ground and rng.random() < box_p), **over)
            elif kind == "d":
                dd = dict(D)
                dd.update({k: v for k, v in c2.items() if k not in ("s", "k")})
                add_door(shell, wall, s, dd, front=(wall == 0))
                if wall == 0 and shell is sh_g:
                    door_xs.append(shell.point(0, s, 0)[0])

    for eo in P.get("extra_openings", ()):
        sh_g.opening(eo["wall"], eo["s"], eo["w"], eo["z0"], eo["h"], arch=eo.get("arch"), rise=eo.get("rise"), reveal=eo.get("reveal", 0.2))
    facade(sh_g, 0, P["ground"], zf + P["sill_h"], W, True)
    zu = z1 + 0.8
    if two or jet:
        up = P["upper_cols"] or tuple("w" for _ in P["ground"])
        facade(sh_u, 0, up, zu, WU, False)
    # sides and back: plainer, but never blank unless it is a party wall
    if not party:
        for wall in (1, 3):
            L = sh_g.wall_len(wall)
            n = P["side_windows"]
            if n and not (wing and wing.get("blocks") == wall):
                for s in _cols(L, n, 0.5):
                    add_win(sh_g, wall, s, zf + P["sill_h"], W, shut=False)
                    if two:
                        add_win(sh_u, wall, s + (jet / 2 if jet else 0.0), zu, WU, shut=False)
            if axis == "x" and P["gable_win"] and P["hip"][0 if wall == 3 else 1] < 0.5:
                Lu = sh_u.wall_len(wall)
                za = (zu if not two else z_plate + 0.25)
                add_win(sh_u, wall, Lu / 2, za, WU, shut=False, w=min(WU["w"], 0.8), h=min(WU["h"], 1.1 if not two else 0.9))
    if axis == "y" and P["gable_win"]:
        for wall in (0, 2):
            if wall == 0 and (two or jet) and P["hip"][0] > 0.4:
                continue
            Lu = sh_u.wall_len(wall)
            za = z_plate + 0.3 if (two or jet) else zu
            if wall == 0 and not (two or jet):
                continue  # the upper_cols already hold the gable windows of a one-and-a-half storey front
            add_win(sh_u, wall, Lu / 2, za, WU, shut=False, w=min(WU["w"], 0.78), h=min(WU["h"], 0.95))
    if axis == "y" and not (two or jet) and P["upper_cols"]:
        facade(sh_u, 0, P["upper_cols"], zu, WU, False)
    if P.get("back_cols"):
        box_keep = box_p
        box_p = 0.0
        facade(sh_g, 2, P["back_cols"], zf + P["sill_h"], W, False)
        if two:
            facade(sh_u, 2, tuple({"k": "w", "s": c["s"]} if isinstance(c, dict) and "s" in c else "w" for c in P["back_cols"]), zu, WU, False)
        box_p = box_keep
    if P["back"]:
        L = sh_g.wall_len(2)
        n = max(2, len(P["ground"]))
        xs = _cols(L, n)
        for i, s in enumerate(xs):
            if i == n - 1 and steps <= 1:
                add_door(sh_g, 2, s, dict(D, col="brown", fanlight=0.0, hood=None, panels=4, planks=True), front=False)
            else:
                add_win(sh_g, 2, s, zf + P["sill_h"], W, shut=False)
            if two:
                add_win(sh_u, 2, s, zu, WU, shut=False)
    if wing:
        Lw = sh_w.wall_len(0)
        for i, c in enumerate(wing.get("ground", ("w",))):
            if c == "w":
                add_win(sh_w, 0, _cols(Lw, len(wing.get("ground", ("w",))))[i], zf + P["sill_h"], W, flower=rng.random() < box_p)
            elif c == "d":
                add_door(sh_w, 0, _cols(Lw, len(wing["ground"]))[i], D)
                door_xs.append(sh_w.point(0, _cols(Lw, len(wing["ground"]))[i], 0)[0])
        if two:
            for i, c in enumerate(wing.get("upper", ("w",))):
                if c == "w":
                    add_win(sh_w, 0, _cols(Lw, len(wing.get("upper", ("w",))))[i], zu, WU)
            if Lw / 2 * math.tan(math.radians(wing.get("pitch", P["pitch"]))) > 1.9:
                add_win(sh_w, 0, Lw / 2, wing.get("z_plate", z_plate) + 0.35, WU, w=0.6, h=0.75, shut=False)
        side = wing.get("side_win")
        if side is not None:
            Ls = sh_w.wall_len(side)
            vis = abs(wing["y0"] - y0)
            add_win(sh_w, side, (vis / 2) if side == 1 else Ls - vis / 2, zf + P["sill_h"], W, w=0.7, shut=False)

    # ------------------------------------------------------------ dormers
    aprons = []
    for dm in P["dormers"]:
        dw = dm.get("w", 1.25)
        dh = dm.get("h", 1.0)
        dxc = x0 + dm["s"]
        setb = dm.get("setback", 0.3)
        yd0 = by0 + setb
        zb = main.height(dxc, yd0) - 0.06
        zs = zb + 0.2
        zp = zs + dh + 0.2
        dp = dm.get("pitch", 50.0)
        zr = zp + (dw / 2) * math.tan(math.radians(dp))
        depth = (zr - z_plate) / math.tan(math.radians(P["pitch"])) - setb + 0.35
        piece = rf.ridge_piece(dxc - dw / 2, dxc + dw / 2, yd0, yd0 + depth, zp, dp, "y", (dm.get("hip", 0.0), 0.0), oh=0.12, verge=(0.14, 0.0),
                               verge_kind=("barge", None), gutter=False, sag=0.0, seed=seed + 31)
        piece.barge_col = trim
        piece.ridge_scale = 0.72
        pieces.append(piece)
        sh = pt.Shell(dxc - dw / 2, yd0, dxc + dw / 2, yd0 + depth, zb, zr)
        cheek = dm.get("cheek")
        dmat = (lambda k, s, z, c=cheek: c) if cheek else (lambda k, s, z: (wall_slot, wall_tint) if not P["upper"] else P["upper"])
        shells.append((sh, dmat, piece.wall_clip(), [zp], (0, 1, 3), (uvo[0] + (dxc - dw / 2 - x0), uvo[1])))
        fr = sh.opening(0, dw / 2, dw - 0.36, zs, dh)
        openings.append((fr, "win", dict(w=dw - 0.36, h=dh, kind=dm.get("kind", "casement"), panes=dm.get("panes", (1, 2)), head=None, shutters=None,
                                         flowerbox=False, col=win_col, sill_col=stone)))
        aprons.append((dxc, dw, yd0))

    # ------------------------------------------------------------ build shells, then fill the openings
    def shade(v):
        # darker toward the ground, and a soft mottling so no wall is one flat tone
        t = min(max(v[2] / 1.3, 0.0), 1.0)
        m = float(vg._NOISE.fbm(np.array([[v[0] * 0.55 + seed, v[1] * 0.55, v[2] * 0.7]], np.float32), 2)[0])
        return (0.83 + 0.17 * t * t * (3 - 2 * t)) * (1.0 + 0.055 * m)

    def painted(mf, sh_):
        """Render and stucco repaint per house and per instance (docs/art/town-colour.md): the wall's tint is re-authored in
        the palette's column 0 and carries the render group's code. Brick and stone are left alone."""
        if g.era is None:
            return mf
        ref = np.asarray(vg.paint_ref(g.era, "render"))
        base = np.maximum(np.asarray(wall_tint, np.float64), 1e-3)
        nu = int(P.get("units") or (2 if party else 1))

        def f(k, s_, z):
            r = mf(k, s_, z) if callable(mf) else mf
            if not str(r[0]).startswith("m_plaster"):
                return r
            u = 0
            if nu > 1 and k in (0, 2):
                L = sh_.wall_len(k)
                t = s_ / L if k == 0 else 1.0 - s_ / L
                u = 1 + min(nu - 1, int(t * nu))
            return (r[0], tuple(float(v) for v in ref * np.asarray(r[1][:3]) / base), vg.paint_alpha("render", u))
        return f

    for (sh, mf, clip, zsp, walls, uo) in shells:
        sh.build(g, painted(mf, sh), clip=clip, zsplit=zsp, uvoff=uo, walls=walls, shade=shade)
    wins = [o for (_f, k_, o) in openings if k_ == "win" and o.get("kind") != "fixed" and o.get("wall") in (1, 3) or (k_ == "win" and o.get("zrel", 0) > 2.0)]
    if wins and age >= 0.55:
        rng.choice(wins)["damage"] = "boarded" if age >= 0.72 else "cracked"
    for fr, kind, o in openings:
        if P.get("units"):      # a row of n dwellings: each house its own paint
            n_ = int(P["units"])
            g.unit = 1 + min(n_ - 1, max(0, int((float(np.asarray(fr)[0, 3]) - x0) / (w / n_))))
        elif party:      # a pair of dwellings: each house its own paint
            g.unit = 1 if float(np.asarray(fr)[0, 3]) < P["x"] else 2
        g.push(fr)
        if kind == "win":
            pt.window(g, o["w"], o["h"], rng, kind=o["kind"], panes=o["panes"], col=o["col"], sill_col=o["sill_col"], head=o["head"], brick=o.get("brick"),
                      shutters=o["shutters"], flowerbox=o["flowerbox"], worn=o.get("worn", 0.0), damage=o.get("damage"))
        else:
            if o.get("head"):
                pt.lintel(g, o["w"], o["h"] + o["fanlight"], o["head"], o["stone"], None, rng)
            pt.door(g, o["w"], o["h"], rng, col=o["col"], frame_col=trim, panels=o["panels"], fanlight=o["fanlight"], steps=o["steps"], hood=o["hood"], planks=o["planks"],
                    anchor=o.get("anchor"), worn=max(0.0, (age - 0.4) * 0.45))
        g.pop()
    g.unit = 0

    # ------------------------------------------------------------ dressings
    if P["plinth"]:
        pb = P["plinth_band"] or (wall_slot, tuple(c * 0.9 for c in wall_tint))
        pt.band(g, sh_g, plinth_top, 0.065, 0.028, pb[0], pb[1], walls=(0, 2) if party else (0, 1, 2, 3), inset=0.03 if party else 0.0)
    if P["string"]:
        pt.band(g, sh_g, z1 - 0.07, 0.13, 0.03, "m_ashlar_trim", P["string"], walls=(0, 2) if party else (0, 1, 2, 3), inset=0.032 if party else 0.0)
    if P["cornice"]:
        walls_c = (0, 2) if axis == "x" else (1, 3)
        pt.band(g, sh_u, z_plate - 0.2, 0.1, 0.045, P["cornice"][0], P["cornice"][1], walls=walls_c, inset=0.047 if party else 0.0)
        pt.band(g, sh_u, z_plate - 0.32, 0.08, 0.025, P["cornice"][0], P["cornice"][1], walls=walls_c, inset=0.027 if party else 0.0)
    if P["quoins"]:
        pt.quoins(g, sh_g, corners=(0, 1, 2, 3) if not wing else P.get("quoin_corners", (0, 1, 2, 3)), z0=(plinth_top or 0) + 0.07, z1=z_plate - 0.05, col=P["quoins"])
        if wing:
            pt.quoins(g, sh_w, corners=(0, 1), z0=(plinth_top or 0) + 0.07, z1=wing.get("z_plate", z_plate) - 0.05, col=P["quoins"])
    if jet:
        _jetty(g, x0, x1, y0, by0, z1, rng)
    if P["timber"]:
        tm = P["timber"]
        _timber(g, sh_u, 0, z1 if (two or jet) else zf + 0.3, main, rng, tm, [o for o in sh_u.openings if o["wall"] == 0], gable=(axis == "y"), z_plate=z_plate)
        for wall in (1, 3):
            _timber(g, sh_u, wall, z1 if (two or jet) else zf + 0.3, main, rng, tm, [o for o in sh_u.openings if o["wall"] == wall], gable=(axis == "x"), z_plate=z_plate)
        _timber(g, sh_u, 2, z1 if (two or jet) else zf + 0.3, main, rng, tm, [o for o in sh_u.openings if o["wall"] == 2], gable=(axis == "y"), z_plate=z_plate)
        if tm.get("ground") and jet:
            for wall in (0, 1, 2, 3):
                _timber(g, sh_g, wall, zf + 0.25, None, rng, tm, [o for o in sh_g.openings if o["wall"] == wall], gable=False, z_plate=z1 - 0.02)

    # ------------------------------------------------------------ bay and porch
    for b_ in (P["bay"] if isinstance(P["bay"], (list, tuple)) else ([P["bay"]] if P["bay"] else [])):
        _bay(g, b_, y0, zf, z1, two, rng, trim, stone, win_col, sty)
    if P["porch"]:
        _porch(g, P["porch"], y0, zf, rng, trim, sty)

    # ------------------------------------------------------------ roof
    info = rf.build(g, pieces, sty, seed=seed)
    for (dxc, dw, yd0) in aprons:
        # a lead apron under each dormer, dressed down over the tiles
        xa_, xb_ = dxc - dw / 2 - 0.06, dxc + dw / 2 + 0.06
        ya_, yb_ = yd0 - 0.13, yd0 + 0.03
        top = [main.height(xa_, ya_) + 0.05, main.height(xb_, ya_) + 0.05, main.height(xb_, yb_) + 0.055, main.height(xa_, yb_) + 0.055]
        g.hexa([(xa_, ya_, top[0] - 0.03), (xb_, ya_, top[1] - 0.03), (xb_, yb_, top[2] - 0.03), (xa_, yb_, top[3] - 0.03),
                (xa_, ya_, top[0]), (xb_, ya_, top[1]), (xb_, yb_, top[2]), (xa_, yb_, top[3])], "m_matte", mats.LEAD)

    # ------------------------------------------------------------ chimneys
    names = "abcdefgh"
    yc = (by0 + y1) / 2
    xc = (bx0 + bx1) / 2
    for i, ch in enumerate(P["chimneys"]):
        cw, cd = ch.get("w", 0.66), ch.get("d", 0.5)
        pos = ch.get("pos", "left")
        inset = ch.get("inset", 0.42)
        if axis == "x":
            cx, cy = {"left": (bx0 + inset, yc), "right": (bx1 - inset, yc), "center": (xc, yc)}.get(pos, pos if not isinstance(pos, str) else (xc, yc))
        else:
            cx, cy = {"left": (xc, y1 - inset), "right": (xc, by0 + inset + 0.6), "center": (xc, yc)}.get(pos, pos if not isinstance(pos, str) else (xc, yc))
            cw, cd = (cd, cw) if not ch.get("keep") else (cw, cd)
        owner = [p for p in pieces if p.sd([(cx, cy, p.z_plate + 0.2)])[0][0] < 0.2] or [main]
        ztop = max(p.z_ridge for p in owner) + min(ch.get("rise", 0.8), 0.95)
        zb = -0.15 if ch.get("external") else min(p.height(cx, cy) for p in owner) - 0.6
        brickish = wall_slot.startswith(("m_brick", "m_stone"))
        pt.chimney(g, cx, cy, zb, ztop, cw, cd, ch.get("slot", wall_slot if brickish else "m_brick_red"), ch.get("tint", wall_tint if brickish else (1, 1, 1)), ch.get("pots", 2),
                   [] if ch.get("external") else owner, rng, "chimney_" + names[i], uvoff=(rng.uniform(0, 2), 0))

    # ------------------------------------------------------------ rainwater
    gcol = P.get("gutter_col") or mats.IRON
    butts = []
    for (a, b, out, gut, piece) in info["eaves"]:
        if not gut or np.linalg.norm(b - a) < 1.6:
            continue
        end, other = (a, b) if rng.random() < 0.5 else (b, a)
        t = (other - end) / np.linalg.norm(other - end)
        top = end + out * 0.045 - Z * 0.11 + t * 0.12
        wall_pt = end + t * 0.34 - out * (piece.oh - 0.05)
        if jet and out[1] < -0.5:
            continue  # no pipe down a jettied front
        pt.downpipe(g, top, (wall_pt[0], wall_pt[1]), col=gcol, kick=(out[0], out[1]))
        bx, by = wall_pt[0] + out[0] * 0.37 + t[0] * 0.1, wall_pt[1] + out[1] * 0.37 + t[1] * 0.1
        if P["barrel"] and not butts and abs(bx) < P["plot"][0] / 2 - 0.42 and abs(by) < P["plot"][1] / 2 - 0.42:
            butts.append(1)
            pt.barrel(g, bx, by, rng, h=0.95, r=0.3)

    # ------------------------------------------------------------ garden
    gd = dict(P["garden"])
    if gd.get("kind"):
        _garden(g, gd, P, door_xs, y0 if not wing else y0, rng, sh_g, sh_w, trim)
    for c in P["climbers"]:
        sh = sh_w if (c.get("wing") and sh_w) else sh_g
        pt.climber(g, sh, c.get("wall", 0), c["s"], 0.3, c.get("z1", z1 + 0.6), rng, spread=c.get("spread", 0.7), flowers=c.get("flowers", mats.FLOWERS[0]))
    if wall_slot.startswith("m_plaster") and age >= 0.45:
        nlost = 1 + int(age > 0.7)
        for i in range(nlost):
            wall = rng.choice((0, 1, 3) if not party else (0,))
            L = sh_g.wall_len(wall)
            pt.render_patch(g, sh_g, wall, rng.uniform(0.5, L - 0.5), zf + rng.uniform(0.25, 0.7), rng, w=rng.uniform(0.6, 1.3), h=rng.uniform(0.4, 0.8))
        wall = rng.choice((1, 3) if not party else (0,))
        pt.render_patch(g, sh_u, wall, sh_u.wall_len(wall) * rng.uniform(0.25, 0.75), z1 + rng.uniform(0.3, 1.2), rng, w=rng.uniform(0.9, 1.6), h=rng.uniform(0.7, 1.2),
                        slot=wall_slot, col=(0.86, 0.87, 0.9))
    for (wall, sx, zz) in P["ties"]:
        pt.tie_plate(g, sh_g, wall, sx, zz, rng)
    if P["ladder"]:
        wall, sx = P["ladder"]
        foot = sh_g.point(wall, sx, 0.0, 0.5)
        pt.ladder(g, foot, sh_g.point(wall, sx + 0.1, 3.0, 0.06), rng)
    if P["woodpile"]:           # (wall, from, to[, height]): firewood against a wall, a pail left beside it
        wp_ = P["woodpile"]
        pt.woodpile(g, sh_g, wp_[0], wp_[1], wp_[2], rng, h=wp_[3] if len(wp_) > 3 else 0.75)
        bp = sh_g.point(wp_[0], wp_[2] + 0.3, 0.0, 0.3)
        pt.bucket(g, bp[0], bp[1], rng)
    if P["extra"]:
        P["extra"](g, rng, dict(x0=x0, x1=x1, y0=y0, y1=y1, zf=zf, z1=z1, z_plate=z_plate, main=main, shell=sh_g, trim=trim, stone=stone, arch_x=x0 + P.get("arch_s", 0.0)))
    return g, dict(pieces=pieces, params=P, z_ridge=max(p.z_ridge for p in pieces), age=age)


# ---------------------------------------------------------------- timber framing

def _timber(g, shell, wall, z0, piece, rng, tm, ops, gable=False, z_plate=None):
    """Oak framing proud of the plaster: sill, plate and mid rail, posts at the corners and beside every opening, studs
    between, a pair of braces. In a gable the studs run up to the rafters."""
    L = shell.wall_len(wall)
    wl = shell.walls[wall]
    n3 = np.array([wl["n"][0], wl["n"][1], 0.0])
    proud, th = 0.035, 0.09
    base_c = tm.get("tint", (0.62, 0.58, 0.55))

    def P3(s, z):
        return shell.point(wall, s, z, proud - th / 2)

    def top_at(s):
        if piece is None or not gable:
            return z_plate
        p = shell.point(wall, s, 0)
        return min(piece.height(p[0], p[1]) - 0.1, piece.z_ridge)

    def beam(sa, za, sb, zb, wd):
        c = vg.tint(base_c, rng, 0.1, 0.03)
        # the main timbers get a real chamfer; the studs stay sharp to keep the count down
        g.beam(P3(sa, za), P3(sb, zb), wd * (1 + rng.uniform(-0.06, 0.06)), th, "m_timber", c, up=n3, uvoff=(rng.uniform(0, 1), rng.uniform(0, 1)), bevel=wd >= 0.145)

    def blocked(sa, sb, za, zb):
        for o in ops:
            if sa < o["s1"] + 0.02 and sb > o["s0"] - 0.02 and za < o["z1"] + 0.02 and zb > o["z0"] - 0.02:
                return True
        return False

    zt = z_plate
    beam(0, z0 + 0.1, L, z0 + 0.1, 0.22)
    beam(0, zt - 0.1, L, zt - 0.1, 0.2)
    posts = [0.1, L - 0.1]
    for o in ops:
        posts += [o["s0"] - 0.075, o["s1"] + 0.075]
        # head and sill rails of the window
        beam(o["s0"] - 0.15, o["z0"] - 0.07, o["s1"] + 0.15, o["z0"] - 0.07, 0.13)
        beam(o["s0"] - 0.15, o["z1"] + 0.07, o["s1"] + 0.15, o["z1"] + 0.07, 0.13)
    posts = sorted(posts)
    studs = []
    sp = tm.get("spacing", 0.62)
    for a, b in zip(posts[:-1], posts[1:]):
        gap = b - a
        if gap > sp * 1.5:
            k = int(round(gap / sp))
            studs += [a + gap * i / k for i in range(1, k)]
    for s in posts:
        beam(s, z0 + 0.2, s, zt - 0.18, 0.2 if s in (0.1, L - 0.1) else 0.15)
    zm = (z0 + zt) / 2
    for s in studs:
        if not blocked(s - 0.05, s + 0.05, z0 + 0.25, zt - 0.25):
            beam(s, z0 + 0.2, s, zt - 0.18, 0.12)
    # braces in the end panels
    if L > 2.5 and tm.get("braces", True):
        for (sa, sb) in ((0.2, min(1.25, L * 0.3)), (L - 0.2, L - min(1.25, L * 0.3))):
            if not blocked(min(sa, sb), max(sa, sb), zm - 0.2, zt - 0.2):
                beam(sa, zt - 1.25 if zt - z0 > 1.6 else z0 + 0.25, sb, zt - 0.2, 0.14)
    if gable and piece is not None:
        ztop = max(top_at(L / 2), zt)
        if ztop - zt > 0.6:
            beam(L / 2, zt, L / 2, ztop - 0.12, 0.17)
            s = L / 2 - sp
            while s > 0.35:
                for ss in (s, L - s):
                    h = top_at(ss)
                    if h - zt > 0.25 and not blocked(ss - 0.05, ss + 0.05, zt + 0.1, h - 0.1):
                        beam(ss, zt, ss, h - 0.08, 0.12)
                s -= sp
            hc = zt + (ztop - zt) * 0.52
            # a collar across the gable
            half = (ztop - hc) / max(ztop - zt, 1e-6) * (L / 2)
            if not blocked(L / 2 - half, L / 2 + half, hc - 0.08, hc + 0.08):
                beam(L / 2 - half + 0.05, hc, L / 2 + half - 0.05, hc, 0.14)


def _jetty(g, x0, x1, y0, yj, z1, rng):
    """The overhang of a jettied floor: a moulded bressumer on joist ends, with brackets at the corners."""
    c = (0.6, 0.56, 0.53)
    g.box((x0 - 0.0, yj, z1 - 0.26), (x1 + 0.0, yj + 0.2, z1 + 0.02), "m_timber", c, bevel=True, uvrot=True)
    g.box((x0, yj + 0.2, z1 - 0.07), (x1, y0 + 0.02, z1 - 0.02), "m_timber", tuple(q * 0.7 for q in c), uvrot=True)
    n = int((x1 - x0) / 0.45)
    for i in range(n + 1):
        x = x0 + 0.1 + (x1 - x0 - 0.2) * i / n
        g.box((x - 0.065, yj + 0.03, z1 - 0.2), (x + 0.065, y0 + 0.02, z1 - 0.07), "m_timber", vg.tint(c, rng, 0.1, 0.03), uvrot=False)
    for x in (x0 + 0.12, x1 - 0.12, (x0 + x1) / 2):
        g.extrude([(x - 0.06, y0, z1 - 0.2), (x - 0.06, yj + 0.06, z1 - 0.2), (x - 0.06, yj + 0.12, z1 - 0.28), (x - 0.06, y0 - 0.02, z1 - 0.75), (x - 0.06, y0, z1 - 0.75)],
                  (0.12, 0, 0), "m_timber", vg.tint(c, rng, 0.08, 0.02))


# ---------------------------------------------------------------- bay window and porch

def _bay(g, b, y_wall, zf, z1, two, rng, trim, stone, win_col, sty):
    """A canted bay: a stone base, lights between slim posts, a stone apron between the floors and a little leaded roof."""
    bw, bd, cant = b.get("w", 2.5), b.get("d", 0.8), b.get("cant", 0.6)
    bx = b["x"]
    pts = [(bx - bw / 2, y_wall + 0.02), (bx - bw / 2 + cant, y_wall - bd), (bx + bw / 2 - cant, y_wall - bd), (bx + bw / 2, y_wall + 0.02)]
    out = [pts[0], pts[1], pts[2], pts[3]]
    slot, tint = b.get("mat", ("m_brick_red", (1, 1, 1)))

    def ring(z0, z1_, grow=0.0, s="m_plaster", col=stone, bevel=True, top=None):
        cx, cy = bx, y_wall
        poly = []
        for (px, py) in out:
            dx, dy = px - cx, py - cy
            poly.append((px + (grow if dx > 0 else -grow) * (1 if abs(dx) > 1e-6 else 0), py - (grow if py < y_wall else 0)))
        g.prism(poly, z0, z1_, s, col, bevel=bevel)

    levels = [(zf + 0.75, 1.55)] + ([(z1 + 0.7, 1.4)] if (two and b.get("storeys", 2) == 2) else [])
    ring(-0.15, levels[0][0] - 0.07, 0.0, slot, tint)
    zprev = None
    for li, (zs, wh) in enumerate(levels):
        ring(zs - 0.08, zs, 0.05)                    # sill course
        ring(zs + wh, zs + wh + 0.16, 0.03)          # head
        # dark core so nothing shows through
        core = [(bx - bw / 2 + 0.12, y_wall), (bx - bw / 2 + cant + 0.04, y_wall - bd + 0.14), (bx + bw / 2 - cant - 0.04, y_wall - bd + 0.14), (bx + bw / 2 - 0.12, y_wall)]
        g.prism(core, zs, zs + wh, "nosnow_interior", mats.DARK, cap_bottom=False, cap_top=False)
        faces = [(out[0], out[1]), (out[1], out[2]), (out[2], out[3])]
        for fi, (a, c) in enumerate(faces):
            a3, c3 = np.array([a[0], a[1], 0.0]), np.array([c[0], c[1], 0.0])
            dvec = c3 - a3
            L = np.linalg.norm(dvec)
            t = dvec / L
            nrm = np.array([t[1], -t[0], 0.0])
            # corner posts
            pp = b.get("post", 0.07)
            for p in (a3, c3):
                g.box((p[0] - pp, p[1] - pp, zs), (p[0] + pp, p[1] + pp, zs + wh), "m_paint", trim, bevel=True)
            ww = L - 0.16
            fr = vg.frame(tuple(a3 + t * (L / 2) + Z * zs + nrm * 0.05), tuple(t), tuple(-nrm))
            g.push(fr)
            pt.window(g, ww, wh, rng, kind="sash", panes=(2 if fi == 1 else 1, 2), col=win_col, head=None, with_sill=False, set_back=0.0,
                      interior="curtains" if fi == 1 else "none")
            g.pop()
        if li + 1 < len(levels):
            ring(zs + wh + 0.16, levels[li + 1][0] - 0.08, 0.0, slot, tint)
        ztop = zs + wh + 0.16
    # cornice and a low lead roof
    ring(ztop, ztop + 0.1, b.get("cornice", 0.09))
    cx = bx
    apex = (cx, y_wall + 0.02, ztop + 0.55)
    rim = [(out[0][0] - 0.1, out[0][1], ztop + 0.1), (out[1][0] - 0.07, out[1][1] - 0.1, ztop + 0.1), (out[2][0] + 0.07, out[2][1] - 0.1, ztop + 0.1), (out[3][0] + 0.1, out[3][1], ztop + 0.1)]
    ridge = [(cx - (bw / 2 - cant) * 0.55, y_wall + 0.02, ztop + 0.5), (cx + (bw / 2 - cant) * 0.55, y_wall + 0.02, ztop + 0.5)]
    if b.get("roof") == "tile":       # a little hipped roof of plain clay tiles (the 1930s bay)
        tc = b.get("roof_tint", (1.1, 0.85, 0.75))
        rs = b.get("roof_slot", "m_roof_clay_plain")
        g.add(rim + ridge, [(0, 1, 4), (1, 2, 5, 4), (2, 3, 5)], rs, np.array([tc] * 4 + [tuple(c * 1.05 for c in tc)] * 2))
        for (p, q) in ((rim[1], ridge[0]), (rim[2], ridge[1])):
            g.tube([p, q], 0.045, rs, tuple(c * 0.9 for c in tc), segs=5)
        return
    lead = mats.LEAD
    g.add(rim + ridge, [(0, 1, 4), (1, 2, 5, 4), (2, 3, 5)], "m_matte", np.array([lead] * 4 + [tuple(c * 1.1 for c in lead)] * 2))
    # lead rolls down the roof
    for (p, q) in ((rim[1], ridge[0]), (rim[2], ridge[1])):
        g.tube([p, q], 0.03, "m_matte", lead, segs=5)


def _porch(g, p, y_wall, zf, rng, trim, sty):
    """An open timber porch with its own little tiled gable."""
    px, pw, pd = p["x"], p.get("w", 1.7), p.get("d", 1.15)
    zt = zf + p.get("h", 2.25)
    col = p.get("col", trim)
    ya = y_wall - pd
    # a stone slab the posts stand on
    g.box((px - pw / 2 - 0.1, ya - 0.12, -0.15), (px + pw / 2 + 0.1, y_wall + 0.02, zf - 0.17 if zf > 0.2 else 0.06), "m_plaster", mats.STONE_GREY, bevel=True)
    for sx in (-1, 1):
        x = px + sx * (pw / 2 - 0.07)
        g.box((x - 0.06, ya, zf - 0.17 if zf > 0.2 else 0.06), (x + 0.06, ya + 0.12, zt), "m_paint", col, bevel=True)
        g.box((x - 0.06, y_wall - 0.1, zf), (x + 0.06, y_wall + 0.02, zt), "m_paint", col)
        g.beam((x, ya + 0.06, zt - 0.06), (x, y_wall, zt - 0.06), 0.1, 0.12, "m_paint", col)
        # curved bracket, read as a diagonal at game distance
        g.beam((x - sx * 0.02, ya + 0.06, zt - 0.5), (x - sx * 0.42, ya + 0.06, zt - 0.1), 0.07, 0.07, "m_paint", col)
        # a low side rail
        g.beam((x, ya + 0.1, zf + 0.75), (x, y_wall, zf + 0.75), 0.05, 0.06, "m_paint", col)
        nb = 5
        for i in range(nb):
            yy = ya + 0.16 + (pd - 0.26) * (i + 0.5) / nb
            g.box((x - 0.017, yy - 0.017, zf + 0.05), (x + 0.017, yy + 0.017, zf + 0.75), "m_paint", col)
    g.beam((px - pw / 2, ya + 0.06, zt - 0.06), (px + pw / 2, ya + 0.06, zt - 0.06), 0.1, 0.12, "m_paint", col)
    piece = rf.ridge_piece(px - pw / 2, px + pw / 2, ya, y_wall, zt, p.get("pitch", 42.0), "y", (0.0, 0.0), oh=0.14, verge=(0.14, 0.0), verge_kind=("barge", None), gutter=False,
                           sag=0.0, seed=7)
    piece.barge_col = col
    piece.ridge_scale = 0.75
    rf.build(g, [piece], p.get("style", sty), seed=rng.randrange(999))
    # king post and collar in the open gable
    zr = piece.z_ridge
    g.beam((px, ya + 0.06, zt), (px, ya + 0.06, zr - 0.1), 0.07, 0.07, "m_paint", col)
    g.beam((px - pw * 0.22, ya + 0.06, zt + (zr - zt) * 0.5), (px + pw * 0.22, ya + 0.06, zt + (zr - zt) * 0.5), 0.06, 0.07, "m_paint", col)


# ---------------------------------------------------------------- the front garden

def _garden(g, gd, P, door_xs, y_front, rng, shell, sh_w, trim):
    """Boundary, gate, path, beds and shrubs between the street edge of the plot and the house front."""
    px, py = P["plot"]
    party = P["party"]
    xa, xb = (-px / 2 + (0.0 if party else 0.08), px / 2 - (0.0 if party else 0.08))
    kind = gd["kind"]
    yb = -py / 2 + (0.3 if kind in ("wall", "stone", "wall_hedge") else 0.18)
    slot = gd.get("slot", P["wall"] if P["wall"].startswith(("m_brick", "m_stone")) else "m_brick_red")
    tint = gd.get("tint", (1, 1, 1))
    gates = []
    for dx in door_xs:
        gates.append((dx - 0.52 - xa, dx + 0.52 - xa))
    gates.sort()
    runs = []
    s = 0.0
    L = xb - xa
    for (g0, g1) in gates:
        runs.append((s, g0))
        s = g1
    runs.append((s, L))
    h = gd.get("h", 0.75 if kind in ("wall", "stone", "wall_hedge") else 0.95)
    for i, (r0, r1) in enumerate(runs):
        if r1 - r0 < 0.25:
            continue
        a, b = (xa + r0, yb), (xa + r1, yb)
        first, last = i == 0, i == len(runs) - 1
        if kind in ("wall", "stone", "wall_hedge"):
            a2 = (a[0] + (0.25 if first else 0.0), a[1])
            b2 = (b[0] - (0.25 if (last and not party) else 0.0), b[1])
            pt.low_wall(g, a2, b2, rng, h=h, slot="m_stone_rubble" if kind == "stone" else slot, col=tint, piers=False, coping=gd.get("coping"))
            if kind == "wall_hedge":
                pt.hedge_run(g, (a[0] + 0.3, yb + 0.45), (b[0] - 0.25, yb + 0.45), rng, h=h + 0.42, th=0.5)
        elif kind == "picket":
            a3 = (a[0] + (0.07 if (party and first) else 0.0), a[1])
            b3 = (b[0] - (0.07 if (party and last) else 0.0), b[1])
            pt.picket_fence(g, a3, b3, rng, h=h, col=gd.get("col", mats.WHITE))
        elif kind == "hedge":
            pt.hedge_run(g, (a[0] + 0.1, yb + 0.2), (b[0] - 0.1, yb + 0.2), rng, h=h, th=0.6)
    # piers and gates
    pier_slot = "m_stone_rubble" if kind == "stone" else slot
    if kind in ("wall", "stone", "wall_hedge"):
        ph = h + 0.34
        ends = [xa + 0.25] + ([] if party else [xb - 0.25])
        for (g0, g1) in gates:
            ends += [xa + g0 - 0.02, xa + g1 + 0.02]
        for ex in ends:
            pt.pier(g, ex, yb, ph, pier_slot, tint, rng, cap_col=gd.get("coping"), ball=gd.get("ball", False), w=0.38)
    for (g0, g1) in gates:
        ga, gb = (xa + g0 + 0.2, yb), (xa + g1 - 0.2, yb)
        gk = gd.get("gate", "iron" if kind in ("wall", "stone", "wall_hedge") else "picket" if kind == "picket" else None)
        if gk == "iron":
            # hung on the left pier, standing a little open
            ang = math.radians(rng.uniform(18, 40))
            L2 = gb[0] - ga[0]
            pt.iron_gate(g, ga, (ga[0] + L2 * math.cos(ang), ga[1] + L2 * math.sin(ang)), h=h + 0.15)
        elif gk == "picket":
            ang = math.radians(rng.uniform(15, 35))
            L2 = gb[0] - ga[0] + 0.3
            g0x = ga[0] - 0.15
            pt.picket_gate(g, (g0x, ga[1]), (g0x + L2 * math.cos(ang), ga[1] + L2 * math.sin(ang)), rng, h=h, col=gd.get("col", mats.WHITE))
    # side returns back to the house front
    ret = gd.get("returns", True)
    if ret:
        sides = [xa + 0.02] + ([] if party else [xb - 0.02])
        for sx in sides:
            a, b = (sx + (0.1 if sx < 0 else -0.1), yb + 0.2), (sx + (0.1 if sx < 0 else -0.1), y_front - 0.05)
            if party:
                a, b = (sx + 0.17, yb + 0.2), (sx + 0.17, y_front - 0.02)
            if kind == "picket":
                pt.picket_fence(g, b, a, rng, h=h, col=gd.get("col", mats.WHITE)) if sx > 0 else pt.picket_fence(g, a, b, rng, h=h, col=gd.get("col", mats.WHITE))
            elif kind == "hedge":
                hx = sx + (0.33 if sx < 0 else -0.33)
                pt.hedge_run(g, (hx, a[1] + 0.25), (hx, b[1]), rng, h=h * 0.95, th=0.5)
            else:
                pt.low_wall(g, a, b, rng, h=h, slot=pier_slot, col=tint, piers=False, coping=gd.get("coping"), th=0.22)
    # paths, beds, shrubs
    for dx in door_xs:
        pt.path(g, (dx, yb - 0.1), (dx, y_front - 0.35), rng, w=0.95)
    beds = gd.get("beds", True)
    colours = gd.get("flowers") or rng.sample(mats.FLOWERS, 3)
    if beds is True:
        edges = sorted([xa + 0.45] + [e for dx in door_xs for e in (dx - 0.62, dx + 0.62)] + [xb - 0.45])
        for a, b in zip(edges[0::2], edges[1::2]):
            if b - a < 0.5:
                continue
            # under the windows, against the house
            pt.flower_bed(g, (b, y_front - 0.06), (a, y_front - 0.06), rng, depth=0.5, colours=colours, tall=True, spacing=gd.get("bed_spacing", 0.42))
            if gd.get("front_bed", True) and (yb + 0.9) < y_front - 0.75:
                off = 0.75 if kind == "wall_hedge" else (0.5 if kind == "hedge" else 0.2)
                pt.flower_bed(g, (a + 0.05, yb + off), (b - 0.05, yb + off), rng, depth=0.38, colours=colours, spacing=gd.get("bed_spacing", 0.42) * 1.15)
    elif beds:
        for (a, b, yy, dep, tall) in beds:   # explicit borders: from a to b along x at y, growing toward the street
            pt.flower_bed(g, (max(a, b), yy), (min(a, b), yy), rng, depth=dep, colours=colours, tall=tall)
    for (sx, sy, r, hh) in gd.get("shrubs", ()):
        pt.shrub(g, sx, sy, rng, r=r, h=hh, col=vg.tint(mats.LEAF_DARK, rng, 0.1, 0.04), flowers=None)


# ---------------------------------------------------------------- the family

BRICK_WARM = (1.0, 1.0, 1.0)
HOUSES = {
    # a red-brick cottage, ridge along the street, two dormers breaking the eaves, white picket fence
    "house_cottage_a": dict(woodpile=(3, 0.9, 2.5, 0.7), seed=11, age=0.55, barrel="front", footprint=(1, 1), w=5.9, d=4.7, storeys=1, knee=0.75, pitch=50.0, axis="x", roof="clay", roof_tint=(1.0, 0.97, 0.94),
                            ground=("w", "d", "w"), win=dict(kind="sash", panes=(2, 2), w=0.95, h=1.35, head="arch"), door=dict(col="green", panels=4, fanlight=0.3, hood=None),
                            dormers=(dict(s=1.33, w=1.3, h=1.0), dict(s=4.57, w=1.3, h=1.0)), chimneys=(dict(pos="left", pots=2), dict(pos="right", pots=1, w=0.5, rise=0.85)),
                            flowerboxes=1.0, garden=dict(kind="picket"), climbers=(dict(s=2.05, z1=3.3, spread=0.55, flowers=mats.FLOWERS[1]),), side_windows=1),
    # cream plaster, green shutters, a half-hipped roof in old brown-red tile, a hedge
    "house_cottage_b": dict(seed=23, age=0.8, ladder=(3, 1.2), footprint=(1, 1), w=5.6, d=4.75, storeys=2, h_ground=2.45, h_upper=2.0, pitch=46.0, axis="x", hip=(0.55, 0.55), roof="clay",
                            roof_tint=(0.8, 0.74, 0.72), wall="m_plaster", plinth=0.8, plinth_band=("m_ashlar_trim", mats.STONE_GREY),
                            ground=("w", "d", "w"), upper_cols=("w", "-", "w"), win=dict(kind="casement", panes=(1, 3), w=0.9, h=1.2, head=None), win_up=dict(h=1.05),
                            shutters=mats.DOOR["sage"], door=dict(col="bottle", panels=4, hood="flat"), chimneys=(dict(pos="center", pots=2, w=0.7),), flowerboxes=1.0,
                            garden=dict(kind="picket", col=mats.srgb("#B9B4A6")), trim=mats.WHITE, gable_win=False, verge="plain", verge_oh=0.12,
                            climbers=(dict(s=0.45, z1=4.2, spread=0.4, flowers=mats.FLOWERS[3]),)),
    # pale limestone, gable to the street, blue-grey slate, a low stone wall
    "house_cottage_c": dict(seed=37, age=0.6, barrel=True, footprint=(1, 1), w=5.2, d=5.0, y_front=-1.85, storeys=1, knee=1.0, pitch=45.0, axis="y", roof="slate", wall="m_stone_ashlar",
                            plinth=0.9, plinth_band=("m_stone_ashlar", (0.9, 0.9, 0.9)), ground=("w", "d"), upper_cols=("w",), win=dict(kind="sash", panes=(2, 2), w=0.95, h=1.3,
                            head="stone"), win_up=dict(w=0.9, h=1.15), door=dict(col="blue", panels=6, fanlight=0.0, hood="flat"), stone=mats.srgb("#E4DAC0"),
                            chimneys=(dict(pos="left", pots=2, slot="m_stone_ashlar", tint=(0.95, 0.95, 0.95)),), garden=dict(kind="stone", h=0.7),
                            verge="plain", verge_oh=0.1, side_windows=1, flowerboxes=1.0, climbers=(dict(s=0.5, z1=3.0, spread=0.45, flowers=mats.FLOWERS[4]),)),
    # a pair of red-brick terraced dwellings under one slate roof, party walls blank, brick garden wall
    "house_terrace_a": dict(seed=41, age=0.4, ties=((0, 4.0, 3.2),), footprint=(1, 1), w=8.0, d=4.75, plot=(8.0, 7.0), storeys=2, h_ground=2.7, h_upper=2.5, pitch=42.0, axis="x", roof="slate", party=True,
                            ground=("d", "w", "w", "d"), upper_cols=("w", "w", "w", "w"), win=dict(kind="sash", panes=(1, 1), w=0.95, h=1.5, head="stone"),
                            win_up=dict(h=1.35), door=dict(col="red", panels=4, fanlight=0.32), floor=0.34, chimneys=(dict(pos="center", pots=4, w=1.05, d=0.5),),
                            garden=dict(kind="wall", h=0.7), string=mats.STONE, cornice=("m_brick_red", (0.9, 0.86, 0.84)), flowerboxes=0.4),
    # the same idea in brown brick and clay tile, lower, with a plaster upper floor, dormers and picket fences
    "house_terrace_b": dict(seed=53, age=0.68, ties=((0, 1.9, 2.9), (0, 6.1, 2.9)), barrel=True, footprint=(1, 1), w=8.0, d=4.6, plot=(8.0, 7.0), storeys=1, h_ground=2.6, knee=0.95, pitch=49.0, axis="x", roof="clay",
                            roof_tint=(1.02, 0.9, 0.8), party=True, wall="m_brick_buff", ground=("w", "d", "d", "w"), win=dict(kind="sash", panes=(2, 2), w=1.0, h=1.35,
                            head="arch", brick=mats.srgb("#A8623E")), door=dict(col="blue", panels=4, fanlight=0.0, hood="flat"), floor=0.17,
                            dormers=(dict(s=1.25, w=1.35, h=1.0, hip=0.0), dict(s=6.75, w=1.35, h=1.0, hip=0.0)), chimneys=(dict(pos="center", pots=3, w=0.9),),
                            garden=dict(kind="picket"), flowerboxes=0.8),
    # the doctor's villa: two tiles wide, hipped slate, a two-storey bay, a porch, quoins, a walled garden
    "house_villa_a": dict(seed=67, age=0.15, footprint=(2, 1), w=10.2, d=4.6, plot=(15.0, 7.0), y_front=-1.55, storeys=2, h_ground=3.0, h_upper=2.7, pitch=40.0, axis="x",
                          hip=(1.0, 1.0), roof="slate", floor=0.5, ground=({"k": "w", "s": 1.35}, {"k": "d", "s": 3.55}, {"k": "-"}, {"k": "w", "s": 9.0}),
                          upper_cols=({"k": "w", "s": 1.35}, {"k": "w", "s": 3.55}, {"k": "-"}, {"k": "w", "s": 9.0}),
                          win=dict(kind="sash", panes=(2, 2), w=1.05, h=1.75, head="keystone"), win_up=dict(h=1.5), door=dict(col="bottle", panels=6, fanlight=0.4, w=1.05, h=2.15),
                          quoins=mats.STONE, string=mats.STONE, cornice=("m_ashlar_trim", mats.STONE), bay=dict(x=1.35, w=2.9, d=0.85, cant=0.7),
                          porch=dict(x=-1.55, w=1.9, d=1.0, h=2.45), chimneys=(dict(pos="left", pots=3, w=0.95, inset=2.6, rise=1.5), dict(pos="right", pots=3, w=0.95, inset=2.6, rise=1.5)),
                          garden=dict(kind="wall", h=0.8, ball=True, bed_spacing=0.95, shrubs=((-6.3, -2.4, 0.5, 1.0), (6.2, -2.3, 0.55, 1.1), (-5.9, 0.6, 0.7, 1.5), (6.1, 1.0, 0.75, 1.6))),
                          side_windows=1, flowerboxes=0.0, gable_win=False, sag=0.03, climbers=(dict(s=5.2, z1=5.2, spread=0.6, flowers=mats.FLOWERS[5]),)),
    # timber-framed and jettied, gable to the street, steep old clay roof, an outside brick stack
    "house_timber_a": dict(woodpile=(3, 1.1, 3.3, 0.9), seed=71, age=0.85, barrel="front", footprint=(1, 1), w=5.3, d=4.6, x=-0.25, stone=mats.srgb("#4A382A"), y_front=-1.45, storeys=1, h_ground=2.5, knee=2.25, pitch=53.0, axis="y", roof="clay",
                           roof_tint=(0.9, 0.82, 0.78), jetty=0.42, wall="m_plaster", wall_tint=mats.CREAM, plinth=None, timber=dict(ground=True),
                           ground=("w", "d"), upper_cols=("w", "w"), win=dict(kind="casement", panes=(2, 3), w=1.1, h=1.15, head=None), win_up=dict(w=1.0, h=1.05),
                           win_col=mats.srgb("#3A2A1E"), trim=mats.srgb("#3A2A1E"), door=dict(col="brown", planks=True, w=1.0, h=1.95), sill_h=0.95,
                           chimneys=(dict(pos=(2.72, 0.9), external=True, w=0.62, d=1.0, pots=2, slot="m_brick_red", tint=(0.95, 0.9, 0.88), rise=0.6, keep=True),),
                           garden=dict(kind="picket", col=mats.srgb("#E9E2CF")), side_windows=0, flowerboxes=1.0, verge_oh=0.3, eave_oh=0.3, sag=0.09,
                           climbers=(dict(s=0.35, z1=2.4, spread=0.3, flowers=mats.FLOWERS[0]),)),
    # an L-shaped corner house: brick with stone quoins, a wing with its gable to the street
    "house_corner_a": dict(seed=83, age=0.3, footprint=(1, 1), w=6.2, d=3.8, x=0.0, y_front=-0.75, storeys=2, h_ground=2.65, h_upper=2.45, pitch=45.0, axis="x", roof="slate",
                           roof_tint=(0.95, 0.95, 1.0), ground=("d", "w", "-", "-"), upper_cols=("w", "w", "-", "-"), win=dict(kind="sash", panes=(2, 2), w=0.9, h=1.4, head="keystone"),
                           win_up=dict(h=1.25), door=dict(col="black", panels=6, fanlight=0.3), quoins=mats.STONE, quoin_corners=(0, 1, 2, 3), floor=0.34,
                           wing=dict(x0=0.45, x1=2.95, y0=-2.25, y1=1.15, ground=("w",), upper=("w",), side_win=3),
                           roof_style=dict(ridge_mat="m_roof_clay", ridge_tint=(0.9, 0.84, 0.8)),
                           chimneys=(dict(pos="left", pots=2), dict(pos=(1.8, 0.7), pots=2, w=0.7, d=0.5, rise=1.0)), garden=dict(kind="wall", h=0.75, beds=((-1.5, 0.3, -0.81, 0.5, True), (0.6, 2.8, -2.31, 0.45, False), (-3.3, -2.8, -0.81, 0.5, True))),
                           side_windows=1, back=True, flowerboxes=0.6, climbers=(dict(s=0.5, z1=4.6, spread=0.5, flowers=mats.FLOWERS[0], wing=True),)),
}


def build(asset_id):
    p = dict(HOUSES[asset_id])
    p.setdefault("era", "1890")
    fp = p.pop("footprint")
    seed = p.pop("seed")
    g, info = build_house(seed, **p)
    info["footprint"] = list(fp)
    return g, info
