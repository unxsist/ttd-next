"""The canal pieces: canal_straight_a, canal_corner_a, canal_tee_a, canal_cross_a, canal_end_a (category building).

    tools/buildpc/bl.sh ships art/blender/ships/canal.py [-- --only=canal_straight_a] [--noexport]
    blender -b --factory-startup --python art/blender/ships/canal.py -- --local --only=canal_corner_a

One tile each (8 x 8 m), origin at the tile's centre at the WATER level (z = 0). A cut of 6.0 m of water centred on the way,
2 m deep to a silted bed, walled in blue engineering brick, with sandstone copings 0.35 m wide whose tops stand 1.0 m above the
water. The towpath (1.6 m of rolled gravel) runs behind the +X coping on the straight and the end, on the outside of the bend on
the corner, and on -X on the tee (the branch takes +X); it reaches 0.95 m over the tile's edge onto the bank (sidecar
`overhang_m`). Behind the other coping a strip of grassy bank runs to the tile's edge. No water surface: the engine draws it
over the `_wet` slots (the walls below z = 0 and the bed).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

TOP, BED, COP = 1.0, -2.0, 0.35
WALL_TOP = TOP - 0.24
TOW = 1.95                  # towpath back edge, measured from the wall face


def wall_run(pl, behind="bank", seed=1, behind_pl=None):
    """A wall along pl (water on its left): brick face, copings, and what lies behind (towpath or bank)."""
    o = [ww.brick_wall(pl, BED - 0.05, WALL_TOP, z_wet=0.0)]
    o += ww.copings(pl, TOP, width=COP, seed=seed)
    bp = behind_pl or pl
    pts = ww.edge_points(pl, COP + 0.05, TOP - 0.02, step=0.18, seed=seed * 3 + 1, keep=0.9)          # along the coping's back
    pts += ww.edge_points(pl, -0.02, (0.03, 0.25), step=0.6, seed=seed * 3 + 2, keep=0.25)            # from the joints just above the water
    if behind == "towpath":
        pts += ww.edge_points(pl, TOW + 0.08, TOP - 0.06, step=0.15, seed=seed * 3 + 3, keep=1.0)       # the towpath's grassy outer edge
    o.append(sk.tufts(pts, h=0.26, seed=seed, blades=(6, 12)))
    if behind == "towpath":
        o.append(ww.strip(bp, COP, TOW, TOP - 0.03, "m_gravel_towpath", name="towpath", fall=0.04, edge=0.15))
    elif behind == "bank":
        o.append(ww.strip(bp, COP, 1.0, TOP - 0.02, "m_earth_bank", name="bank", fall=0.02))
    return o


def corner_pl(c, a0, a1, p_in, p_out, r=0.5):
    """A wall turning a corner: p_in, then an arc of radius r about c, then p_out."""
    return [p_in] + ww.arc(c, r, a0, a1, 8) + [p_out]


def ring(x, y, z, facing=(0, 1)):
    """A mooring ring on its staple in a coping."""
    o = [sk.box(x - 0.05, x + 0.05, y - 0.05, y + 0.05, z - 0.01, z + 0.03, sk.IRON, 0.008, "staple", "fittings", grid=0)]
    t = rs.revolve([(0.065, -0.012), (0.085, -0.012), (0.085, 0.012), (0.065, 0.012), (0.065, -0.012)], "X" if abs(facing[0]) > 0.5 else "Y", (x, y, z + 0.02), 12, sk.IRON,
                   "ring", "fittings")
    t.data.transform(Matrix.Rotation(math.radians(70), 4, "X" if abs(facing[1]) > 0.5 else "Y") if False else Matrix.Identity(4))
    o.append(t)
    return o


from mathutils import Matrix  # noqa: E402


def milepost(x, y, z):
    o = [rs.revolve([(0, -0.3), (0.09, -0.3), (0.09, 0.55), (0.11, 0.6), (0.06, 0.72), (0, 0.74)], "Z", (x, y, z), 12, "m_iron_paint", "milepost", "fittings")]
    o.append(sk.box(x - 0.13, x + 0.13, y - 0.03, y + 0.03, z + 0.4, z + 0.62, "m_paint_beam_white", 0.01, "milepost_plate", "fittings", grid=0))
    return o


def straight():
    o = wall_run([(3.0, -4.0), (3.0, 4.0)], "towpath", seed=1) + wall_run([(-3.0, 4.0), (-3.0, -4.0)], "bank", seed=2)
    o.append(ww.bed([(-3.0, -4.0), (3.0, -4.0), (3.0, 4.0), (-3.0, 4.0)], BED))
    o += ring(3.18, -1.5, TOP) + ring(-3.18, 2.2, TOP)
    o += milepost(4.6, 1.0, TOP - 0.05)
    return o, dict(ways=["-Y", "+Y"], towpath="+X")


def corner():
    c = (4.0, -4.0)
    inner = ww.arc(c, 1.0, 180, 90, 18)
    outer = ww.arc(c, 7.0, 90, 180, 40)
    o = wall_run(inner, "bank", seed=3, behind_pl=None)[:-1] + [ww.strip(inner, COP, 0.9, TOP - 0.02, "m_earth_bank", name="bank")]
    o += wall_run(outer, "towpath", seed=4)
    o.append(ww.bed(ww.arc(c, 1.0, 90, 180, 18)[::-1] + ww.arc(c, 7.0, 180, 90, 40)[::-1], BED) if False else ww.bed(
        ww.arc(c, 7.0, 90, 180, 40) + ww.arc(c, 1.0, 180, 90, 18), BED))
    o += ring(-1.9, 1.9, TOP)
    return o, dict(ways=["-Y", "+X"], towpath="outside")


def tee():
    o = wall_run([(-3.0, 4.0), (-3.0, -4.0)], "towpath", seed=5)
    lo = corner_pl((3.5, -3.5), 180, 90, (3.0, -4.0), (4.0, -3.0))
    hi = corner_pl((3.5, 3.5), 270, 180, (4.0, 3.0), (3.0, 4.0))
    o += wall_run(lo, "bank", seed=6) + wall_run(hi, "bank", seed=7)
    o.append(ww.bed([(-3.0, -4.0), (3.0, -4.0), (3.0, 4.0), (-3.0, 4.0)], BED))
    o.append(ww.bed([(3.0, -3.0), (4.0, -3.0), (4.0, 3.0), (3.0, 3.0)], BED - 0.001))
    return o, dict(ways=["-Y", "+X", "+Y"], towpath="-X")


def cross():
    o = []
    for k, rot in enumerate((0, 90, 180, 270)):
        R = Matrix.Rotation(math.radians(rot), 2)
        pl = corner_pl((3.5, -3.5), 180, 90, (3.0, -4.0), (4.0, -3.0))
        pl = [tuple(R @ __import__("mathutils").Vector(p)) for p in pl]
        o += wall_run(pl, "bank", seed=8 + k)
    o.append(ww.bed([(-3.0, -4.0), (3.0, -4.0), (3.0, 4.0), (-3.0, 4.0)], BED))
    o.append(ww.bed([(3.0, -3.0), (4.0, -3.0), (4.0, 3.0), (3.0, 3.0)], BED - 0.001))
    o.append(ww.bed([(-4.0, -3.0), (-3.0, -3.0), (-3.0, 3.0), (-4.0, 3.0)], BED - 0.001))
    return o, dict(ways=["-Y", "+X", "+Y", "-X"], towpath="none")


def end():
    pl = [(3.0, -4.0), (3.0, 2.5)] + ww.arc((2.5, 2.5), 0.5, 0, 90, 8) + [(-2.5, 3.0)] + ww.arc((-2.5, 2.5), 0.5, 90, 180, 8) + [(-3.0, -4.0)]
    o = [ww.brick_wall(pl, BED - 0.05, WALL_TOP, z_wet=0.0)]
    o += ww.copings(pl, TOP, width=COP, seed=11)
    o.append(ww.strip([(3.0, -4.0), (3.0, 2.6)], COP, TOW, TOP - 0.03, "m_gravel_towpath", name="towpath", fall=0.04, edge=0.15))
    rest = ww.arc((2.5, 2.5), 0.5, 15, 90, 6) + [(-2.5, 3.0)] + ww.arc((-2.5, 2.5), 0.5, 90, 180, 8) + [(-3.0, -4.0)]
    o.append(ww.strip(rest, COP, 1.0, TOP - 0.02, "m_earth_bank", name="bank"))
    o.append(ww.bed([(-3.0, -4.0), (3.0, -4.0), (3.0, 3.0), (-3.0, 3.0)], BED))
    o += ring(1.0, 3.18, TOP) + ring(-1.6, 3.18, TOP)
    return o, dict(ways=["-Y"], towpath="+X")


PIECES = {"canal_straight_a": straight, "canal_corner_a": corner, "canal_tee_a": tee, "canal_cross_a": cross, "canal_end_a": end}


def build(args):
    only = str(args.get("only", "")).split(",") if args.get("only") else list(PIECES)
    for aid in only:
        ww.init()
        objs, meta = PIECES[aid]()
        objs = [p for p in objs if p is not None]
        ob = sk.finish(objs, aid)
        ww.apply_story([ob], ww.tide_story(0.0, 0.22, seed=hash(aid) % 97))
        anchors = {"water_centre": [0.0, 0.0, 0.0]}
        info = dict(water=dict(water_z=0.0, bed_z=BED, coping_z=TOP, channel_halfwidth=3.0, wet_slots=["m_brick_blue_wet", "m_silt_wet"],
                               note="z = 0 is the canal's water surface; the engine draws its water over the _wet slots"),
                    ways=meta["ways"], towpath=meta["towpath"], towpath_width=1.6, overhang_m=0.95, tile=8.0, module="canal")
        notes = (f"Canal piece ({', '.join(meta['ways'])}), towpath {meta['towpath']}. Origin at the tile centre on the water surface; mirror X for the towpath on the "
                 "other side. The towpath reaches 0.95 m beyond the tile edge onto the bank.")
        if args.get("local") or sk.LOCAL:
            sk.local_shot(aid, [ob], views=str(args.get("views", "q,top")).split(","))
            continue
        ww.export_building(aid, ob, info=info, notes=notes, anchors=anchors, footprint=(1, 1), age=0.75, ground_z=0.0, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
