"""wagon_grain_a: a covered grain hopper wagon of about 1905, built on the rolling stock area's own kit so it is the same
family as wagon_coal_a, wagon_van_a and wagon_brake_a (the same underframe, the same boards and ironwork, the same shared
wheelset wagon_wheelset_a, the same weathering, export and review).

    tools/buildpc/bl.sh industry art/blender/industry/wagon_grain.py [-- --noexport] [--noreview]

What makes it a grain wagon and not a van, from the game camera: three loading hatches on the roof with a running board
between them and an end ladder up to it (one hatch lid thrown open), no side doors, and two iron discharge hoppers under
the floor between the wheels. Bulk grain was loaded through the roof and let out through the hoppers' slides into the
mill's pit. Red-oxide boards (a new slot, m_wood_oxide: named m_wood_* so the shared layer weathers it as wagon timber),
pale with grain dust round the hatches.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROLLING = os.path.abspath(os.path.join(HERE, "..", "rolling"))
for p in (os.path.join(HERE, ".."), ROLLING):
    if p not in sys.path:
        sys.path.insert(0, p)

import numpy as np  # noqa: E402

import rs  # noqa: E402
import standards as S  # noqa: E402
import kit  # noqa: E402
import story  # noqa: E402
import wagons as W  # noqa: E402

AID = "wagon_grain_a"
OX = "m_wood_oxide"
S.MATERIALS.setdefault(OX, (S._srgb(112, 58, 44), 0.74, 0.0))      # red oxide on wagon boards, faded and chalky
import surf  # noqa: E402
surf.SURFACES.setdefault(OX, surf.SURFACES["m_wood_grey"])         # the same photographed boards under the paint as the grey wagons
L, BODY, YA, YB, X_BODY, Z0 = W.L, W.BODY, W.YA, W.YB, W.X_BODY, W.Z0
IR, NB, ST, GR = W.IR, W.NB, W.ST, W.GR


def hopper(y0, y1, seed):
    """An iron discharge hopper under the floor: a frustum of plate down to a slide-door outlet, a lever to work it."""
    zt, zb = S.FLOOR_Z - 0.02, 0.68
    xt, xb = 0.52, 0.17
    yc = (y0 + y1) / 2
    yb0, yb1 = yc - 0.14, yc + 0.14
    V = [(-xt, y0, zt), (xt, y0, zt), (xt, y1, zt), (-xt, y1, zt), (-xb, yb0, zb), (xb, yb0, zb), (xb, yb1, zb), (-xb, yb1, zb)]
    F = [(4, 5, 1, 0), (5, 6, 2, 1), (6, 7, 3, 2), (7, 4, 0, 3), (7, 6, 5, 4), (0, 1, 2, 3)]       # outward: the sloping sides face out and down; closed under the floor
    o = [rs.mesh("hopper", V, F, IR, part="hoppers", smooth=False)]
    o.append(rs.box(-xb - 0.03, xb + 0.03, yb0 - 0.03, yb1 + 0.03, zb - 0.07, zb, NB, 0.004, "hopper_slide", "hoppers"))
    o.append(rs.box(xb + 0.03, xb + 0.42, yc - 0.02, yc + 0.02, zb - 0.05, zb - 0.02, NB, 0.0, "slide_rod", "hoppers"))
    o.append(rs.bar([(xb + 0.42, yc, zb - 0.035), (xb + 0.52, yc, zb + 0.35)], 0.025, 0.03, NB, 0.003, "slide_lever", "hoppers", up=(0, 1, 0)))
    # ribs down the hopper's faces
    for f in (0.3, 0.7):
        ya, yb_ = y0 + (y1 - y0) * f, yb0 + (yb1 - yb0) * f
        for s in (-1, 1):
            o.append(rs.bar([(s * (xt + 0.006), ya, zt - 0.02), (s * (xb + 0.006), yb_, zb + 0.02)], 0.03, 0.02, IR, 0.002, "hopper_rib", "hoppers", up=(s, 0, 0)))
    return o


def body(seed=8):
    o = []
    z1 = Z0 + 1.95
    side = W.boards("+X", X_BODY, YA, YB, Z0, z1, 0.166, "b", OX, 0.055, name="side_boards", seed=seed, mix=(0.12, 0.06))
    o += rs.both(side)
    fr_ = []
    panels = [YA, -0.83, 0.83, YB]
    for (a0, b0, a1, b1, nb) in ((YA, Z0, YA + 0.10, z1, 6), (YB - 0.10, Z0, YB, z1, 6), (YA, Z0, YB, Z0 + 0.09, 0), (YA, z1 - 0.10, YB, z1, 0),
                                 (-0.83 - 0.05, Z0, -0.83 + 0.05, z1, 6), (0.83 - 0.05, Z0, 0.83 + 0.05, z1, 6)):
        fr_ += W.strap("+X", X_BODY, a0, b0, a1, b1, slot=OX, proud=0.03, name="framing", part="framing", bolts=nb)
    for i in range(3):
        a, b = panels[i] + 0.08, panels[i + 1] - 0.08
        d = 1 if i != 1 else -1
        fr_.append(rs.bar([(X_BODY + 0.016, a if d > 0 else b, Z0 + 0.12), (X_BODY + 0.016, b if d > 0 else a, z1 - 0.12)], 0.026, 0.085, OX, 0.004, "brace", "framing",
                          up=(1, 0, 0)))
    for q in fr_:
        o += rs.both(q)
    for sy, fr in ((-1, "-Y"), (1, "+Y")):
        o.append(W.boards(fr, sy * BODY / 2, -X_BODY + 0.045, X_BODY - 0.045, Z0, z1 - 0.02, 0.166, "b", OX, 0.055, name="end_boards", seed=seed + 5 + sy, mix=(0.12, 0.06)))
        W.gable(o, fr, sy * BODY / 2, z1 - 0.01, slot=OX)
        for x in (-0.45, 0.45):
            o += W.strap(fr, sy * BODY / 2, x - 0.045, Z0 - 0.25, x + 0.045, z1 + 0.18, slot=OX, proud=0.05, name="end_stanchion", part="framing", bolts=6)
        o += W.strap(fr, sy * BODY / 2, -X_BODY, Z0, X_BODY, Z0 + 0.09, slot=OX, proud=0.03, name="end_rail", part="framing")
    # the end ladder at +Y up to the running board: iron stiles and rungs
    yl = BODY / 2 + 0.11
    for x in (-0.2, 0.2):
        o.append(rs.bar([(x, BODY / 2 + 0.02, Z0 + 0.1), (x, yl, Z0 + 0.25), (x, yl, z1 + 0.05), (x, BODY / 2 + 0.02, z1 + 0.3)], 0.014, 0.04, IR, 0.002, "ladder_stile", "ladder",
                        up=(1, 0, 0), fillet=0.05))
    for k in range(7):
        z = Z0 + 0.35 + k * 0.27
        o.append(rs.tube([(-0.2, yl, z), (0.2, yl, z)], 0.011, IR, 6, name="ladder_rung", part="ladder"))
    roof_z = W._roof(o, z1 - 0.01)
    o.append(rs.box(-X_BODY + 0.06, X_BODY - 0.06, YA + 0.06, YB - 0.06, z1 - 0.06, z1 - 0.02, "nosnow_interior", 0.0, "ceiling"))
    # the hatches: square coamings on the roof, lids on hinges; the middle one thrown open
    zt = roof_z(0.0)
    for k, yh in enumerate((-1.55, 0.0, 1.55)):
        hw = 0.3
        o.append(rs.box(-hw, hw, yh - hw, yh + hw, zt - 0.06, zt + 0.07, OX, 0.006, "hatch_coaming", "hatches"))
        if k == 1:
            o.append(rs.box(-hw + 0.03, hw - 0.03, yh - hw + 0.03, yh + hw - 0.03, zt + 0.05, zt + 0.06, "nosnow_interior", 0.0, "hatch_hole", "hatches"))
            # the lid thrown right back on its hinges, lying on the roof
            lid = rs.box(-hw - 0.025, hw + 0.025, -0.012, 0.012, 0.0, 2 * hw + 0.05, OX, 0.004, "hatch_lid", "hatches")
            rs.rot(lid, "X", -62.0)
            rs.move(lid, 0.0, yh + hw + 0.03, zt + 0.075)
            o.append(lid)
        else:
            o.append(rs.box(-hw - 0.025, hw + 0.025, yh - hw - 0.025, yh + hw + 0.025, zt + 0.07, zt + 0.095, OX, 0.004, "hatch_lid", "hatches"))
            o.append(rs.box(-0.05, 0.05, yh - hw - 0.05, yh - hw - 0.02, zt + 0.03, zt + 0.09, IR, 0.0, "hatch_catch", "hatches"))
        for s in (-1, 1):
            o.append(rs.box(s * 0.17 - 0.025, s * 0.17 + 0.025, yh + hw + 0.005, yh + hw + 0.04, zt + 0.04, zt + 0.095, IR, 0.0, "hatch_hinge", "hatches"))
    # the running board along the ridge between the hatches, on little iron brackets
    for (ya, yb) in ((YA + 0.15, -1.55 - 0.36), (-1.55 + 0.36, -0.36), (0.36, 1.55 - 0.36), (1.55 + 0.36, YB + 0.05)):
        o.append(rs.box(-0.14, 0.14, ya, yb, zt + 0.06, zt + 0.09, "m_wood", 0.004, "running_board", "running_board"))
        for yy in (ya + 0.1, yb - 0.1):
            o.append(rs.box(-0.11, 0.11, yy - 0.02, yy + 0.02, zt - 0.02, zt + 0.06, IR, 0.0, "board_bracket", "running_board"))
    # under the floor: two hoppers between the wheels
    o += hopper(-0.85, -0.18, seed)
    o += hopper(0.18, 0.85, seed + 1)
    # no checker's chalk on this one: at game distance the kit's chalk marks read as letters
    # the story: grain dust gone pale round the hatches and down the roof, rust weeping from the strapping, road dirt low
    sides = [q for q in o if q.name.startswith("side_boards")]
    for k, sd in enumerate(sides):
        sg = 1 if k % 2 == 0 else -1
        for yh in (-0.83, 0.83, YA + 0.05, YB - 0.05):
            for dy in (-0.07, 0.07):
                story.mark(sd, story.run_down_flat(yh + dy, z1 - 0.02, 1.1, 0.022, 0.03, seed=k * 5 + int(yh * 10) + int(dy * 100), strength=0.8, sign=sg), (0.5, 0.32, 0.2))
    return o, {"hatch_a": (0.0, -1.55, zt + 0.1), "hatch_b": (0.0, 0.0, zt + 0.1), "hatch_c": (0.0, 1.55, zt + 0.1),
               "outlet_a": (0.0, -0.515, 0.6), "outlet_b": (0.0, 0.515, 0.6)}


def main():
    args = kit.args()
    rs.init()
    body_objs, anchors = body()
    body_objs += W.underframe()
    anchors.update({"coupler_front": (0, -L / 2, S.COUPLER_Z), "coupler_rear": (0, L / 2, S.COUPLER_Z)})
    meshes = {W.WHEEL_ID: rs.finish([rs.wheelset(W.D_W, S.WHEEL_SPOKES["wagon"], W.WHEEL_ID, NB)], W.WHEEL_ID)}
    entries = [{"mesh": W.WHEEL_ID, "kind": "wheelset", "at": [0, sy * W.AXLE_Y, W.R_W], "radius": W.R_W} for sy in (-1, 1)]
    if "noreport" not in args:
        kit.report(AID, body_objs, meshes, entries, budget=80000)
    story.oil_running_gear(meshes, W.R_W)
    ob = rs.finish(body_objs, AID)
    notes = ("Covered grain hopper wagon of about 1905: red-oxide planked body with no side doors, three loading hatches on the roof (the middle lid "
             "thrown open) reached by a running board and an end ladder at +Y, two iron discharge hoppers under the floor between the wheels with their "
             "slides and levers. Carries grain (10 t in content). Anchors hatch_a..c (where grain pours in), outlet_a/b (where it runs out). " + W.COMMON)
    kit.export_vehicle(AID, ob, {}, entries, anchors, L, notes, axles=kit.axle_table(entries), dry="noexport" in args, extra={"shared_part_meshes": [W.WHEEL_ID]},
                       all_meshes=meshes, soot=W.grime(z_roof=3.05), age=0.65)
    for o_ in [ob] + list(meshes.values()):
        o_.hide_render = True
    if "noexport" not in args and "noreview" not in args:
        import stage
        stage.review(AID, args, shots=("far", "near"), targets={"near": (-0.3, 0.0, 1.7), "macro": (-1.2, -0.6, 1.9)}, angle=30.0, seed=23)


if __name__ == "__main__":
    main()
