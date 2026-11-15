"""The airport's ground pieces: runway, taxiway and apron tiles (category `airport`).

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ap_pieces.py [--only=jet] [--noexport] [--norender]

Runway pieces are one tile along Y and the runway's full width across (grass 3 tiles, paved 4, jet 6). The far end of a
runway is the same piece turned 180 degrees: in a piece's own frame the runway's END is toward -Y and its middle toward +Y.
Order from each end (docs/mechanics/18-aircraft-and-airports.md): end (2 rows), threshold (2), tdz (3), aim (2), tdz (3), then
mid and gap alternating. Taxiway and apron pieces are 1 x 1 tiles.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ap_kit as P  # noqa: E402
import rs  # noqa: E402
import standards as S  # noqa: E402
from lib import shapes  # noqa: E402

CATEGORY = "airport"
T = 8.0
SURF = {
    # name: (tiles across, paved width, pavement slot, shoulder slot, centreline width, edge stripe, piano keys a side, tdz bars a side, aim (inner, width), lights)
    "grass": (3, 24.0, "m_airfield_grass", None, 0, 0, 0, 0, None, False),
    "paved": (4, 30.0, "m_runway_concrete", "m_runway_shoulder", 0.6, 0.9, 4, 2, (4.0, 4.5), False),
    "jet": (6, 45.0, "m_runway_asphalt", "m_runway_shoulder", 0.9, 0.9, 6, 3, (5.5, 6.0), True),
}


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for s in argv:
        if s.startswith("--"):
            k, _, v = s[2:].partition("=")
            a[k] = v if v else True
    return a


def runway_piece(surface, role):
    nt, wp, slot, sh, cw, es, keys, bars, aim, lights = SURF[surface]
    W = nt * T
    objs = [P.slab(wp, T, slot, name="pavement", u0=wp / 2 + 2.0)]
    if sh and W > wp:
        for sx in (1, -1):
            objs.append(P.slab((W - wp) / 2, T, sh, name="shoulder", cx=sx * (wp + (W - wp) / 2) / 2, grid=0.75))
    white, yellow = [], []
    anchors = {}
    if surface != "grass":
        if role != "end":
            for sx in (1, -1):
                x = sx * (wp / 2 - es / 2 - 0.3)
                white.append(P.rect(x - es / 2, x + es / 2, -T / 2, T / 2))
        if role == "mid":
            white.append(P.rect(-cw / 2, cw / 2, -3.0, 3.0))
        if role in ("tdz", "aim"):
            white.append(P.rect(-cw / 2, cw / 2, -2.2, 2.2))
        if role == "threshold":
            sw = 1.8
            inner = 1.8 * 1.5
            for sx in (1, -1):
                for k in range(keys):
                    x0 = inner + k * (sw * 2)
                    if x0 + sw > wp / 2 - 2.0:
                        break
                    white.append(P.rect(sx * x0, sx * (x0 + sw), -T / 2 + 0.4, T / 2) if sx > 0 else P.rect(-(x0 + sw), -x0, -T / 2 + 0.4, T / 2))
        if role == "tdz":
            for sx in (1, -1):
                for k in range(bars):
                    x0 = 3.0 + k * 3.0
                    q = P.rect(x0, x0 + 1.8, -3.0, 3.0) if sx > 0 else P.rect(-x0 - 1.8, -x0, -3.0, 3.0)
                    white.append(q)
        if role == "aim":
            a0, aw = aim
            white += [P.rect(a0, a0 + aw, -T / 2, T / 2), P.rect(-a0 - aw, -a0, -T / 2, T / 2)]
        if role == "end":
            # one yellow chevron per row, pointing toward the runway (+Y)
            h = wp / 2 - 1.0
            for sx in (1, -1):
                a = Vector((sx * h, -T / 2 + 0.6, 0))
                b = Vector((0.0, T / 2 - 1.4, 0))
                d = (b - a).normalized()
                nrm = Vector((-d.y, d.x, 0)) * 0.45
                lo, hi = a - nrm, a + nrm
                elo = lo + d * (-lo.x / d.x)            # both edges clipped at the centre line: a clean mitre
                ehi = hi + d * (-hi.x / d.x)
                q = [(lo.x, lo.y), (elo.x, elo.y), (ehi.x, ehi.y), (hi.x, hi.y)]
                if sx < 0:
                    q = q[::-1]
                yellow.append(q)
        if lights:
            for sx, side in ((1, "r"), (-1, "l")):
                x = sx * (wp / 2 + 0.6)
                col = "emit_runway_edge"
                if role == "threshold":
                    col = "emit_runway_green"
                if role == "end":
                    col = "emit_runway_red"
                objs += P.edge_light(x, 0.0, slot=col)
                anchors[f"light_edge_{side}"] = (x, 0.0, 0.33)
            if role == "threshold":
                for k, x in enumerate(np.linspace(-wp / 2 + 2.0, wp / 2 - 2.0, 8)):
                    anchors[f"light_threshold_{k}"] = (float(x), -T / 2 + 0.2, 0.08)
            if role == "end":
                anchors["light_approach_0"] = (0.0, -T / 2, 0.5)
            if role in ("mid", "gap", "tdz", "aim"):
                anchors["light_centre"] = (0.0, 0.0, 0.06)
    else:
        if role == "threshold":
            for sx in (1, -1):
                objs += P.marker_board(sx * (wp / 2 - 0.2), -T / 2 + 0.5, rot=(90 if sx > 0 else 0) + 0.0, name="marker")
            for x in (-6.0, -2.0, 2.0, 6.0):
                b = rs.box(x - 0.8, x + 0.8, -T / 2 + 0.4, -T / 2 + 0.6, P.TOP, P.TOP + 0.22, "m_airfield_marker", name="board", part="markers")
                objs.append(b)
    if white:
        objs.append(P.paint_quads(white, "m_runway_paint", name="paint_white"))
    if yellow:
        objs.append(P.paint_quads(yellow, "m_runway_paint_yellow", name="paint_yellow"))
    ob = rs.join([o for o in objs if o is not None], f"airport_rwy_{surface}_{role}", "piece")
    return ob, anchors, nt


def taxi_piece(kind):
    objs = [P.slab(T, T, "m_taxi_asphalt", name="taxi")]
    y_, w = [], 0.3
    yl = []
    if kind in ("straight", "tee", "cross", "hold"):
        y_.append(P.rect(-w / 2, w / 2, -T / 2, T / 2))
    if kind == "cross":
        y_.append(P.rect(-T / 2, -w / 2, -w / 2, w / 2))
        y_.append(P.rect(w / 2, T / 2, -w / 2, w / 2))
    if kind == "corner":
        y_ += P.arc_band(T / 2, -T / 2, T / 2, w, 180, 90, n=14)
    if kind == "tee":
        y_ += P.arc_band(T / 2, -T / 2, T / 2, w, 180, 90, n=14)
        y_ += P.arc_band(T / 2, T / 2, T / 2, w, 180, 270, n=14)
    if kind == "hold":
        # runway toward -Y: two dashed lines on its side, two solid on the taxiway side
        for yy in (-1.05, -0.45):
            x = -T / 2
            while x < T / 2 - 0.1:
                y_.append(P.rect(x, min(x + 0.9, T / 2), yy - 0.15, yy + 0.15))
                x += 1.8
        for yy in (0.45, 1.05):
            y_.append(P.rect(-T / 2, T / 2, yy - 0.15, yy + 0.15))
    objs.append(P.paint_quads(y_, "m_runway_paint_yellow", name="taxi_line"))
    return rs.join([o for o in objs if o is not None], f"airport_taxi_{kind}", "piece")


VARIANTS = {"": (0, 0.0), "_b": (1, 4.0), "_c": (2, 0.0), "_d": (3, 4.0)}     # suffix: (quarter turns, UV shift m): the slab joints stay on the grid


def apron_piece(kind, variant="", number=None):
    """An apron tile. variant turns the slab's texture by quarter turns and shifts it half a tile (joints stay at 2 and 6 m), so
    neighbouring tiles do not repeat; number paints a faded stand number beside the lead-in, readable from the cockpit."""
    turns, shift = VARIANTS[variant]
    sl = P.slab(T, T, "m_apron_concrete", name="apron", u0=T / 2 + 2.0 + shift, v0=T / 2 + 2.0 + shift)
    if turns:
        rs.xf(sl, Matrix.Rotation(math.radians(90 * turns), 4, "Z"))
    objs = [sl]
    if kind == "stand":
        q = [P.rect(-0.15, 0.15, -2.4, T / 2)]
        q.append(P.rect(-1.2, 1.2, -2.95, -2.65))
        if number is not None:
            import ac_kit
            rects, length = ac_kit.letter_rects(str(number), 1.1, gap=0.2)
            x0 = 2.9
            for (r0, r1, b0, b1) in rects:          # read by a pilot taxiing toward -Y: text runs toward -X, tops toward -Y
                q.append([(x0 - r1, 1.6 - b1), (x0 - r0, 1.6 - b1), (x0 - r0, 1.6 - b0), (x0 - r1, 1.6 - b0)])
        objs.append(P.paint_quads(q, "m_runway_paint_yellow", name="lead_in"))
        r = [P.rect(-T / 2 + 0.3, -T / 2 + 0.5, -T / 2 + 0.3, T / 2 - 0.3), P.rect(T / 2 - 0.5, T / 2 - 0.3, -T / 2 + 0.3, T / 2 - 0.3)]
        objs.append(P.paint_quads(r, "m_runway_paint_red", name="restraint"))
    name = "airport_apron" + ("" if kind == "plain" else "_" + kind) + variant + (f"_{number:02d}" if number is not None else "")
    return rs.join([o for o in objs if o is not None], name, "piece")


def story_piece(ob, kind, role=None, W=8.0, seed=0.0):
    import story
    rs.white_vertex_colour(ob)
    if kind == "runway" and role in ("tdz", "aim"):
        story.mark(ob, P.tyre_rubber(W, 0.75 if role == "tdz" else 0.55), (0.22, 0.21, 0.20))
    if kind == "runway" and role in ("mid", "gap", "threshold"):
        story.mark(ob, P.tyre_rubber(W, 0.18), (0.30, 0.29, 0.28))
    if kind == "runway" and "grass" not in ob.name:
        story.mark(ob, P.scuffs(0.22, 3.0, 0.61, "grunge_blotch"), (0.62, 0.60, 0.57))
    if kind == "runway" and role == "end":
        story.mark(ob, P.scuffs(0.35, 8.0, 0.3, "grunge_blotch"), (0.55, 0.52, 0.48))
    if kind == "apron":                           # the paint itself scuffed and dirtied by tyres and de-icer
        def fade(Pp, N):
            return np.clip(0.45 * story.ss(0.3, 0.8, story.sample("grunge_blotch", Pp[:, 0] / 2.5 + seed, Pp[:, 1] / 2.5)), 0, 0.5) * (Pp[:, 2] > P.TOP + 0.003)
        story.mark(ob, fade, (0.55, 0.52, 0.47))
    if kind == "taxi" and "corner" in ob.name:     # tyre scrub where nose wheels turn on the curve
        def scrub(Pp, N):
            r = np.hypot(Pp[:, 0] - T / 2, Pp[:, 1] + T / 2)
            return np.clip(0.45 * np.exp(-((r - T / 2) / 0.8) ** 2) * (0.4 + story.sample("streaks_rain", r / 3.0, np.arctan2(Pp[:, 1], Pp[:, 0]))), 0, 0.6)
        story.mark(ob, scrub, (0.28, 0.27, 0.26))
    if kind == "taxi":
        def line(Pp, N):
            return np.clip(0.35 * np.exp(-(Pp[:, 0] / 0.9) ** 2) * (0.5 + story.sample("streaks_rain", Pp[:, 0] / 6.0, Pp[:, 1] / 5.0)), 0, 0.6)
        story.mark(ob, line, (0.35, 0.34, 0.33))
    if kind == "apron":
        story.mark(ob, P.scuffs(0.4, 5.0, 0.17 + seed), (0.40, 0.37, 0.33))
        if "stand" in ob.name:                    # where the nose wheel stops and the engines idle: oil, tyre scrub, hydraulic drips
            def stand(Pp, N):
                stop = np.exp(-((Pp[:, 0] / 0.9) ** 2 + ((Pp[:, 1] + 2.4) / 1.6) ** 2))
                lead = (np.exp(-(Pp[:, 0] / 0.35) ** 2) + 0.7 * np.exp(-((np.abs(Pp[:, 0]) - 2.6) / 0.5) ** 2)) * (Pp[:, 1] > -2.6) * 0.9
                drip = story.ss(0.45, 0.85, story.sample("oil_grease", Pp[:, 0] / 3.0 + 0.4, Pp[:, 1] / 3.0)) * 0.8
                return np.clip(0.75 * stop + 0.35 * lead * story.sample("streaks_rain", Pp[:, 0] / 2.0, Pp[:, 1] / 4.0) + drip, 0, 0.85)
            story.mark(ob, stand, (0.30, 0.28, 0.25))
    if kind == "runway" and role and "grass" in ob.name:
        story.mark(ob, P.scuffs(0.15, 9.0, 0.5, "grunge_blotch"), (0.85, 0.82, 0.65))

        def worn(Pp, N):                         # the take-off line worn into the turf, wheel tracks either side of it
            x = Pp[:, 0]
            band = 0.5 * np.exp(-(x / 3.5) ** 2) + 0.6 * np.exp(-((np.abs(x) - 1.6) / 0.35) ** 2)
            return np.clip(0.6 * band * (0.45 + 0.8 * story.sample("grunge_blotch", x / 7.0 + 0.3, Pp[:, 1] / 11.0)), 0, 0.5)
        story.mark(ob, worn, (0.86, 0.80, 0.62))
    story.bake_into_colour(ob)


def export(ob, pid, tiles, anchors, notes, extra=None):
    from ttd import wb
    import ac_export
    surf = ac_export.install_surfaces()
    surf.SURFACES.update(P.SURFACES)
    ex = {"tiles": tiles, "surfaces": surf.table([m.name for m in ob.data.materials if m]), "age": 0.5,
          "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1],
                                       "metallic": S.MATERIALS[m.name][2]} for m in ob.data.materials if m and m.name in S.MATERIALS}}
    if extra:
        ex.update(extra)
    return wb.export_asset(ob, pid, CATEGORY, footprint_tiles=None, anchors=anchors, ground=True, notes=notes, extra=ex, vertex_color="ACTIVE")


def main():
    a = args()
    only = a.get("only")
    made = []
    K.init()
    rows = []
    for surface in ("grass", "paved", "jet"):
        if only and only not in (surface, "runway"):
            continue
        roles = ("end", "threshold", "tdz", "aim", "mid", "gap") if surface != "grass" else ("threshold", "plain")
        for role in roles:
            r = "mid" if role == "plain" else role
            ob, anchors, nt = runway_piece(surface, r)
            pid = f"airport_rwy_{surface}_{role}"
            ob.name = pid
            story_piece(ob, "runway", r, SURF[surface][1])
            rows.append((ob, pid, [nt, 1], anchors, f"runway piece ({surface}, {role}): one tile along Y, the runway's full width across; the runway's end is "
                                                    f"toward -Y in this frame (turn 180 degrees at the far end)", {"surface": surface, "role": role}))
    if not only or only == "taxi":
        for k in ("straight", "corner", "tee", "cross", "hold"):
            ob = taxi_piece(k)
            story_piece(ob, "taxi")
            notes = {"straight": "taxiway along Y", "corner": "a quarter turn joining the -Y edge to the +X edge", "tee": "along Y with a branch to +X",
                     "cross": "four ways", "hold": "taxiway along Y with the holding position across it; the runway is toward -Y (dashed lines on its side)"}[k]
            rows.append((ob, f"airport_taxi_{k}", [1, 1], {}, notes, None))
    if not only or only == "apron":
        for i, v in enumerate(VARIANTS):
            ob = apron_piece("plain", v)
            story_piece(ob, "apron", seed=0.31 * i)
            rows.append((ob, "airport_apron" + v, [1, 1], {}, "apron tile" + (f" (variant {v[1:]}: the same concrete turned and shifted, its own stains; pick "
                                                                                "one per tile from a hash of the tile so the apron never repeats)" if v else
                                                                                "; variants airport_apron_b/_c/_d break the repeat"), None))
        for n in [None] + list(range(1, 13)):
            ob = apron_piece("stand", "_b" if n and n % 2 else "", number=n)
            story_piece(ob, "apron", seed=0.13 * (n or 0))
            pid = "airport_apron_stand" + (f"_{n:02d}" if n else "")
            rows.append((ob, pid, [1, 1], {"stand_stop": (0.0, -2.8, 0.0)}, "aircraft stand: the yellow lead-in along Y from +Y, the nose stops at the bar near -Y"
                         + (f"; stand number {n} painted beside the lead-in" if n else "; airport_apron_stand_01.._12 carry their stand numbers"), None))
    for ob, pid, tiles, anchors, notes, extra in rows:
        if not a.get("noexport"):
            export(ob, pid, tiles, anchors, notes, extra)
        made.append(ob)
    if not a.get("norender"):
        review(rows, a)


def review(rows, a):
    """All pieces laid out as short runways and a taxiway corner, from the game camera."""
    from ttd import wb
    import surf
    surf.dress(True, True)
    objs = []
    x = 0.0
    lay = {}
    for ob, pid, tiles, anchors, notes, extra in rows:
        lay[pid] = ob
    seq = ["end", "end", "threshold", "threshold", "tdz", "tdz", "tdz", "aim", "aim", "tdz", "tdz", "tdz", "mid", "gap", "mid", "gap"]
    xs = {"grass": -40.0, "paved": -4.0, "jet": 40.0}
    for surface in ("grass", "paved", "jet"):
        for i, role in enumerate(seq):
            r = role if surface != "grass" else ("threshold" if role == "threshold" else "plain")
            pid = f"airport_rwy_{surface}_{r}"
            if pid not in lay:
                continue
            d = shapes.duplicate(lay[pid], f"{pid}_{i}")
            rs.xf(d, Matrix.Translation((xs[surface], -60.0 + i * T, 0.0)))
            objs.append(d)
    for ob, *_ in rows:
        ob.hide_render = True
    for pid, (x, y, rot) in {"airport_taxi_hold": (70.0, -20.0, 0), "airport_taxi_straight": (70.0, -12.0, 0), "airport_taxi_tee": (70.0, -4.0, 0),
                             "airport_taxi_corner": (70.0, 4.0, 0), "airport_apron_stand": (78.0, -4.0, 90), "airport_apron": (78.0, -12.0, 0)}.items():
        if pid in lay:
            d = shapes.duplicate(lay[pid], pid + "_r")
            rs.xf(d, Matrix.Translation((x, y, 0.0)) @ Matrix.Rotation(math.radians(rot), 4, "Z"))
            objs.append(d)
    import ac_export
    g = ac_export.review_ground(True)
    for shot, tgt in (("far", (20.0, -20.0, 0.0)), ("near", (40.0, -44.0, 0.0)), ((110.0, 135.0, 2.8, 36.0), (-4.0, -30.0, 0.0))):
        name = shot if isinstance(shot, str) else "mid"
        wb.gamecam(objs, wb.out(f"airport_runways_{name}.jpg"), shot=shot if not isinstance(shot, str) or shot != "far" else (260.0, 135.0, 2.0, 40.0),
                   target=tgt, samples=int(a.get("samples", 48)), ground=False)


if __name__ == "__main__":
    main()
