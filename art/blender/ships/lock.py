"""Locks: lock_chamber_a_r<N>, lock_head_lower_a_r<N>, lock_head_upper_a_r<N> (N = rise 1..4 m) and their gate leaves
lock_gate_lower_a_r<N>_r/_l and lock_gate_upper_a_r/_l (category building; docs/mechanics/15-water.md 4.3).

    tools/buildpc/bl.sh ships art/blender/ships/lock.py [-- --rise=2] [--only=head_lower,chamber,head_upper] [--noexport]
    blender -b --factory-startup --python art/blender/ships/lock.py -- --local --rise=2 --only=head_lower

Every piece is one tile (8 x 8 m) with the lock's axis along Y, origin at the tile's centre, z = 0 at the LOW water. A lock is a
row of 3 to 6 tiles: a lower head at the low end, chamber segments, an upper head at the high end turned 180 degrees. In each
head -Y is the outer end (the pound outside) and +Y the chamber; the gates hang 1 m in from the outer edge (y = -3), so the
chamber is the row less a metre at each end. Chamber 6.0 m wide between coursed limestone walls, the copings at rise + 1.0;
the towpath (1.6 m) behind the +X coping, the bank behind -X (as the canal pieces: it reaches 0.95 m over the tile edge).

Gates: oak mitre gates, two leaves per head, each its own mesh (kind gate) with its origin on the heel post's axis (the hinge),
swinging about Z: leaves meet at a mitre pointing into the chamber when shut (closed_deg), and fold into the recesses in the
chamber walls when open (open_deg). Each leaf carries its balance beam (the white-tipped timber the keeper leans on to push
it), its walkway and handrail; the lower leaves carry their paddle gear. The lower leaves span the whole rise; the upper ones
stand on the breast wall at +rise (their mesh is the same for every rise: place them with at.z = rise).
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402
from mathutils import Matrix  # noqa: E402

BED = -2.0
HW = 3.0                  # half the chamber's width
GY = -3.0                 # the gates' line
REC = 0.45                # recess depth for the open leaf
REC_END = 0.45            # recess runs from GY to here along y
HINGE_X = HW + 0.12
MITRE = 18.0              # degrees the closed leaves stand off square
LEAF_T = 0.36


def top(rise):
    return rise + 1.0


def wall_side(sgn, rise, recess, seed, behind):
    """One side's wall (sgn +1 = +X): straight, or with the gate recess; copings; what lies behind."""
    T = top(rise)
    zc = T - 0.24
    o = []
    if recess:
        pts = [(HW, -4.0), (HW, GY - 0.05), (HW + REC, GY - 0.05), (HW + REC, REC_END), (HW, REC_END), (HW, 4.0)]
    else:
        pts = [(HW, -4.0), (HW, 4.0)]
    if sgn < 0:
        pts = [(-x, y) for (x, y) in pts][::-1]
    for a, b in zip(pts[:-1], pts[1:]):
        o += ww.ashlar_face([a, b], -0.6, zc, z_wet=0.0, seed=seed + int(10 * (a[1] + 5)))
        o.append(ww.sweep([a, b], [(0.6, BED - 0.1), (0.03, BED - 0.1), (0.03, -0.6), (0.6, -0.6)], "m_ashlar_wet", name="wall_foot", part="walls"))
    o += ww.copings(pts, T, width=0.5, thick=0.3, seed=seed, block=(0.8, 1.3))
    straight = [(HW, -4.0), (HW, 4.0)] if sgn > 0 else [(-HW, 4.0), (-HW, -4.0)]
    wpts = ww.edge_points(straight, 0.5 + (REC if recess else 0.0) + 0.04, T - 0.02, step=0.2, seed=seed + 5, keep=0.9)
    wpts += ww.edge_points(pts, -0.02, (rise + 0.15, T - 0.5), step=0.7, seed=seed + 6, keep=0.2)
    o.append(sk.tufts(wpts, h=0.26, seed=seed, blades=(6, 12)))
    if behind == "towpath":
        o.append(ww.strip(straight, 0.5 + (REC if recess else 0.0), 1.95, T - 0.03, "m_gravel_towpath", name="towpath", fall=0.04, edge=0.15))
    else:
        o.append(ww.strip(straight, 0.5 + (REC if recess else 0.0), 1.0, T - 0.02, "m_earth_bank", name="bank"))
    if recess:   # the paving over the recess, flush with the copings' back
        rp = [(HW + 0.5, GY - 0.05), (HW + 0.5, REC_END)] if sgn > 0 else [(-HW - 0.5, REC_END), (-HW - 0.5, GY - 0.05)]
        o.append(ww.strip(rp, 0.0, REC, T - 0.02, "m_ashlar_trim", name="recess_cap", fall=0.0, depth=0.3))
    return o


def bollards_and_gear(rise, head=True, upper=False):
    T = top(rise)
    o = []
    for sgn in (1, -1):
        for y in ((2.6,) if head else (-2.0, 2.0)):
            o += sk.bollard(sgn * (HW + 0.95), y, T, r=0.11, h=0.42, slot="m_iron_paint", double=False)
        if head:
            # ground paddle gear: a cast-iron pillar with its rack, the pinion box and the spindle for the windlass
            gx, gy = sgn * (HW + 1.05), 1.25
            o.append(rs.revolve([(0, -0.02), (0.2, -0.02), (0.18, 0.08), (0.11, 0.14), (0.1, 0.9), (0.14, 0.95), (0.14, 1.02), (0, 1.03)], "Z", (gx, gy, T), 14, "m_iron_paint",
                                "paddle_pillar", "gear"))
            o.append(sk.box(gx - 0.13, gx + 0.13, gy - 0.1, gy + 0.1, T + 0.75, T + 1.0, "m_iron_paint", 0.01, "pinion_box", "gear", grid=0))
            o.append(sk.box(gx - 0.03, gx + 0.03, gy + 0.02, gy + 0.08, T + 0.6, T + 1.55, "m_iron", 0.004, "rack", "gear", grid=0))
            o.append(rs.tube([(gx, gy - 0.1, T + 0.88), (gx, gy - 0.22, T + 0.88)], 0.02, sk.IRON, 6, name="spindle", part="gear"))
            # stone steps down the recess end and a worn kerb where the keeper walks
            o.append(sk.box(sgn * (HW + 0.55) - 0.4, sgn * (HW + 0.55) + 0.4, REC_END + 0.6, REC_END + 1.2, T - 0.02, T + 0.04, "m_ashlar_trim", 0.01, "step", "gear",
                            grid=0))
    if not head:
        # a ladder in a recess of the +X chamber wall, its iron rungs, from the coping to below the low water
        for z in np.arange(-1.2, top(rise) - 0.3, 0.3):
            o.append(rs.tube([(HW - 0.02, -0.25, z), (HW + 0.06, -0.25, z), (HW + 0.06, 0.25, z), (HW - 0.02, 0.25, z)], 0.014, sk.IRON, 5, name="rung", part="ladder"))
    return o


def sill_lower():
    """A mitred stone sill across the bed under the closed lower gates, its point toward the chamber."""
    t = math.tan(math.radians(MITRE))
    pts = [(-HW, GY - 0.3), (0.0, GY - 0.3 + HW * t), (HW, GY - 0.3), (HW, GY + 0.25), (0.0, GY + 0.25 + HW * t), (-HW, GY + 0.25)]
    return [rs.plate(pts, 0.32, "m_ashlar_wet", "+Z", BED + 0.32, name="sill", part="sill", chamfer=0.02, grid=0.6)]


def breast_wall(rise):
    """The upper head's breast wall: the step in the bed under the upper gates, from the chamber bed up to the upper sill."""
    o = ww.ashlar_face([(-HW, GY + 0.25), (HW, GY + 0.25)], -0.6, rise - 1.75, z_wet=rise - 0.2, seed=41)
    o.append(rs.plate([(-HW, -4.0), (HW, -4.0), (HW, GY + 0.27), (-HW, GY + 0.27)], 0.3, "m_silt_wet", "+Z", rise + BED, name="upper_bed", part="bed", chamfer=0.0, grid=1.0))
    t = math.tan(math.radians(MITRE))
    # the upper sill: a chevron under the closed leaves, its point out toward the upper pound (-Y), on the upper bed
    pts = [(-HW, GY + 0.25), (0.0, GY + 0.25 - HW * t), (HW, GY + 0.25), (HW, GY - 0.3), (0.0, max(GY - 0.3 - HW * t, -3.99)), (-HW, GY - 0.3)]
    o.append(rs.plate(pts, 0.27, "m_ashlar_wet", "+Z", rise + BED + 0.27, name="upper_sill", part="sill", chamfer=0.02, grid=0.6))
    return o


def leaf(z0, z1, beam_z, paddles=True, name="leaf"):
    """One gate leaf for the +X side, hinge at the origin, square across the lock (along -X) at rotation 0. Beam toward +X."""
    Lg = HW / math.cos(math.radians(MITRE)) + 0.02 - (HINGE_X - HW)
    o = []
    G = "m_timber_gate"
    # heel post (rounded at the quoin) and mitre post
    o.append(rs.revolve([(0, z0), (0.17, z0), (0.17, beam_z + 0.2), (0, beam_z + 0.2)], "Z", (0, 0, 0), 14, G, "heel_post", "leaf"))
    o.append(sk.box(-Lg, -Lg + 0.28, -LEAF_T / 2, LEAF_T / 2, z0, z1 + 0.05, G, 0.02, "mitre_post", "leaf", grid=0))
    # rails across, closer together toward the bottom (where the pressure is)
    H = z1 - z0
    for f in (0.0, 0.14, 0.3, 0.5, 0.72, 0.94):
        z = z0 + H * f
        o.append(sk.box(-Lg + 0.1, -0.1, -LEAF_T / 2 + 0.02, LEAF_T / 2 - 0.04, z, z + 0.26, G, 0.015, "rail", "leaf", grid=0))
    # vertical planking on the upstream face (+Y at rotation 0: the face toward the chamber when the mitre points there)
    xs = np.arange(-Lg + 0.3, -0.15, 0.22)
    for k, x in enumerate(xs):
        p = sk.box(x, x + 0.2, LEAF_T / 2 - 0.06, LEAF_T / 2, z0 + 0.02, z1, G, 0.008, "plank", "leaf", grid=0)
        if k % 3 == 1:
            rs.set_tone(p, 0.12)
        o.append(p)
    # the downstream face: rails show, a diagonal iron brace from heel foot to mitre head
    o.append(rs.bar([(-0.2, -LEAF_T / 2 - 0.02, z0 + 0.3), (-Lg + 0.35, -LEAF_T / 2 - 0.02, z1 - 0.3)], 0.12, 0.03, "m_iron_paint", 0.005, "brace", "leaf", up=(0, -1, 0)))
    for (x, z) in ((-0.15, z0 + 0.15), (-0.15, z1 - 0.15), (-Lg + 0.15, z0 + 0.15), (-Lg + 0.15, z1 - 0.15)):
        o.append(sk.box(x - 0.35 * (1 if x > -1 else -1), x + 0.05 * (1 if x > -1 else -1), -LEAF_T / 2 - 0.025, LEAF_T / 2 + 0.025, z - 0.06, z + 0.06, "m_iron_paint",
                        0.004, "strap", "leaf", grid=0))
    # the walkway on top and its handrail on the downstream side
    o.append(sk.box(-Lg, 0.0, -LEAF_T / 2 - 0.32, LEAF_T / 2, z1 + 0.05, z1 + 0.12, G, 0.01, "walkway", "leaf", grid=0))
    for x in np.linspace(-Lg + 0.15, -0.3, 4):
        o.append(rs.tube([(x, -LEAF_T / 2 - 0.27, z1 + 0.12), (x, -LEAF_T / 2 - 0.27, z1 + 1.05)], 0.022, "m_paint_beam_white", 6, name="stanchion", part="leaf"))
    o.append(rs.tube([(-Lg + 0.15, -LEAF_T / 2 - 0.27, z1 + 1.05), (-0.3, -LEAF_T / 2 - 0.27, z1 + 1.05)], 0.025, "m_paint_beam_white", 6, name="handrail", part="leaf"))
    # gate paddles: two racks standing up from the top rail, their pinion boxes, the paddle frames on the face
    if paddles:
        for x in (-Lg * 0.32, -Lg * 0.68):
            o.append(sk.box(x - 0.025, x + 0.025, -0.05, 0.0, z1 - 0.2, z1 + 0.85, sk.IRON, 0.004, "gate_rack", "leaf", grid=0))
            o.append(sk.box(x - 0.12, x + 0.12, -0.13, 0.05, z1 + 0.55, z1 + 0.78, "m_iron_paint", 0.01, "gate_pinion", "leaf", grid=0))
            o.append(sk.box(x - 0.32, x + 0.32, LEAF_T / 2, LEAF_T / 2 + 0.05, z0 + 0.25, z0 + 0.95, "m_iron_paint", 0.008, "paddle_frame", "leaf", grid=0))
    # the balance beam: from over the heel post back across the coping, tapering, white at its end
    bl = 4.4
    o.append(rs.plate([(0.35, -0.17, 0.02), (bl - 0.6, -0.14, 0.02), (bl - 0.6, 0.14, 0.02), (0.35, 0.17, 0.02)], 0.34, G, "+Z", beam_z + 0.17, name="beam", part="beam",
                      chamfer=0.02, grid=0.5) if False else sk.box(-0.35, bl - 0.6, -0.16, 0.16, beam_z - 0.16, beam_z + 0.16, G, 0.025, "beam", "beam", grid=0.8))
    o.append(sk.box(bl - 0.6, bl, -0.15, 0.15, beam_z - 0.15, beam_z + 0.15, "m_paint_beam_white", 0.025, "beam_end", "beam", grid=0))
    o.append(sk.box(-0.25, 0.25, -0.22, 0.22, beam_z - 0.25, beam_z + 0.22, "m_iron_paint", 0.01, "beam_strap", "beam", grid=0))
    return o


def leaf_mesh(mid, z0, z1, beam_z, paddles, side):
    ob = sk.part_mesh(leaf(z0, z1, beam_z, paddles), mid)
    if side < 0:
        ob.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
        ob.data.flip_normals()
        ob.data.update()
    return ob


def head(rise, upper):
    o = wall_side(1, rise, True, 100 + rise, "towpath") + wall_side(-1, rise, True, 200 + rise, "bank")
    o += bollards_and_gear(rise, head=True, upper=upper)
    o.append(ww.bed([(-HW, GY + 0.25 if upper else -4.0), (HW, GY + 0.25 if upper else -4.0), (HW, 4.0), (-HW, 4.0)], BED))
    if upper:
        o += breast_wall(rise)
    else:
        o += sill_lower()
    return o


def chamber(rise):
    o = wall_side(1, rise, False, 300 + rise, "towpath") + wall_side(-1, rise, False, 400 + rise, "bank")
    o += bollards_and_gear(rise, head=False)
    o.append(ww.bed([(-HW, -4.0), (HW, -4.0), (HW, 4.0), (-HW, 4.0)], BED))
    return o


def build(args):
    rises = [int(r) for r in str(args.get("rise", "1,2,3,4")).split(",")]
    only = str(args.get("only", "head_lower,head_upper,chamber,gates")).split(",")
    local = args.get("local") or sk.LOCAL
    gates_done = False
    for rise in rises:
        T = top(rise)
        water = dict(low_z=0.0, high_z=float(rise), bed_z=BED, coping_z=T, chamber_x=[-HW, HW], gate_y=GY, chamber_side="+Y", outside_side="-Y",
                     wet_slots=["m_ashlar_wet", "m_silt_wet"], note="z = 0 is the low water; the chamber's water rises from low_z to high_z")
        for kind in only:
            ww.init()
            if kind == "gates":
                parts = {}
                zl0, zl1 = BED + 0.3, T - 0.15
                for side, sfx in ((1, "r"), (-1, "l")):
                    mid = f"lock_gate_lower_a_r{rise}_{sfx}"
                    parts[mid] = leaf_mesh(mid, zl0, zl1, T + 0.3, True, side)
                if not gates_done:
                    for side, sfx in ((1, "r"), (-1, "l")):
                        mid = f"lock_gate_upper_a_{sfx}"
                        parts[mid] = leaf_mesh(mid, BED + 0.27 + 0.02, 1.0 - 0.15, 1.3, False, side)
                    gates_done = True
                if local:
                    sk.local_shot(f"lock_gates_r{rise}", list(parts.values()), views=["q"])
                    continue
                import kit
                from ttd import wb
                for mid, p in parts.items():
                    kit.weather(p, {}, [], None, strength=0.5, floor=0.5, samples=16)
                    if args.get("noexport"):
                        continue
                    wb.export_asset(p, mid, "building", ground=False, notes="lock gate leaf: origin on the heel post's axis (the hinge); swings about Z. Rotation 0 is square across "
                                    "the lock; see the head's sidecar for closed_deg and open_deg.", extra={"part_of": "lock_head_*", "age": 0.7}, vertex_color="ACTIVE",
                                    part_kind="gate", wmask_ground_z=None)
                continue
            upper = kind == "head_upper"
            aid = {"head_lower": f"lock_head_lower_a_r{rise}", "head_upper": f"lock_head_upper_a_r{rise}", "chamber": f"lock_chamber_a_r{rise}"}[kind]
            objs = head(rise, upper) if kind.startswith("head") else chamber(rise)
            ob = sk.finish([p for p in objs if p is not None], aid)
            ww.apply_story([ob], ww.tide_story(0.0, float(rise) + 0.15, seed=rise * 7 + len(kind)))
            entries = []
            if kind.startswith("head"):
                gz = float(rise) if upper else 0.0
                for side, sfx in ((1, "r"), (-1, "l")):
                    mid = f"lock_gate_upper_a_{sfx}" if upper else f"lock_gate_lower_a_r{rise}_{sfx}"
                    entries.append({"mesh": mid, "kind": "gate", "axis": [0, 0, 1], "at": [side * HINGE_X, GY, gz], "closed_deg": (MITRE if upper else -MITRE) * side, "open_deg": -88.0 * side,
                                    "side": "right" if side > 0 else "left", "swing_s": 6.0})
            anchors = {"paddle_r": [HW + 1.05, 1.25, T + 0.9], "paddle_l": [-HW - 1.05, 1.25, T + 0.9], "sill": [0.0, GY, BED + 0.3]} if kind.startswith("head") else \
                {"ladder": [HW, 0.0, T]}
            wtr = dict(water)
            if kind.startswith("head"):
                wtr["outside_water_z"] = float(rise) if upper else 0.0
                wtr["outside_bed_z"] = (float(rise) if upper else 0.0) + BED
            info = dict(water=wtr, rise=rise, module="lock", piece=kind, tile=8.0, towpath="+X", overhang_m=0.95)
            notes = (f"Lock piece ({kind}, rise {rise} m). Origin at the tile centre, z = 0 at the LOW water; -Y is the outer end of a head, +Y the chamber. "
                     + ("Place at the high end turned 180 degrees; its gates hang at at.z = rise. " if upper else "")
                     + "The gate leaves' entries give the hinge (`at`), closed_deg and open_deg (degrees about Z).")
            if local:
                sk.local_shot(aid, [ob], views=str(args.get("views", "q")).split(","))
                continue
            ww.export_building(aid, ob, info=info, notes=notes, entries=entries, anchors=anchors, footprint=(1, 1), age=0.75, ground_z=0.0, dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
