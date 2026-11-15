"""Cabs built the way a coachbuilder built them: panels, pillars, recessed glass, a separate radiator and bonnet, swept
mudguards. Replaces the lofted lorry cab of 1930s lorries (a soft blob) and serves the light lorry of 1912.

bonneted(spec) -> (objects, anchors). Nose at y0 (the radiator's front), -Y forward, z = 0 on the road.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)
_ROLLING = os.path.join(HERE, "..", "rolling")
if _ROLLING not in sys.path:
    sys.path.append(_ROLLING)

import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

from lib import shapes  # noqa: E402
import rs  # noqa: E402
import roadveh as R  # noqa: E402
import rv_lorry  # noqa: E402,F401  (registers the second paint slots)

NB, CH, GLC = "nosnow_black", "m_chrome", "glass_car"
P1, P2 = "m_lorry_paint", "m_lorry_paint2"


def fix_normals(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def rrect(w, z0, z1, rt, rb=0.01, n=5):
    """A rounded rectangle in XZ (half width w, from z0 to z1, top corner radius rt, bottom rb), CCW seen from -Y."""
    pts = []
    for (cx, cz, r, a0) in ((w - rb, z0 + rb, rb, -90), (w - rt, z1 - rt, rt, 0), (-w + rt, z1 - rt, rt, 90), (-w + rb, z0 + rb, rb, 180)):
        for k in range(n + 1):
            a = math.radians(a0 + 90 * k / n)
            pts.append((cx + r * math.cos(a), cz + r * math.sin(a)))
    return pts


def loft(name, sections, slot, part="body", cap=True, sharp=40.0):
    """A closed skin through [(y, [(x, z), ...])] sections of equal point count."""
    loops = [[(x, y, z) for (x, z) in sec] for (y, sec) in sections]
    ob = shapes.bridge_loops(loops, name=name, mat=slot, part=part, closed_loops=True, cap_start=cap, cap_end=cap)
    rs.material(slot)
    fix_normals(ob)
    rs.sharp(ob, sharp)
    return ob


def mudguard(ya, za, R_, x, width, phi0=200.0, phi1=25.0, tail=None, crown=0.05, thick=0.012, slot=P2, name="mudguard", valance=0.0):
    """A crowned mudguard over a wheel (axle at y = ya, z = za), its centre line at x: an arc of radius R_ from phi0 (in front,
    degrees from +Y in the YZ plane) over the top to phi1, then optionally straight on to `tail` = (y, z) (a running board)."""
    path = []
    for p in np.linspace(phi0, phi1, 22):
        a = math.radians(p)
        path.append((x, ya + R_ * math.cos(a), za + R_ * math.sin(a)))
    if tail is not None:
        y_, z_ = path[-1][1], path[-1][2]
        for t in np.linspace(0.15, 1.0, 5):
            path.append((x, y_ + (tail[0] - y_) * t, z_ + (tail[1] - z_) * t))
    path = path[::-1] if path[0][1] > path[-1][1] else path
    hw = width / 2
    sec = []
    for b in np.linspace(-hw, hw, 9):
        sec.append((crown * (1 - (b / hw) ** 2), b))
    for b in np.linspace(hw, -hw, 9):
        e = 0.0 if abs(abs(b) - hw) > 1e-6 else 0.0
        sec.append((crown * (1 - (b / hw) ** 2) - thick - e, b))
    if valance > 0:                     # the turned-down outer edge
        sec = [(a, b) for (a, b) in sec]
    ob = shapes.sweep(sec, path, name=name, mat=slot, part="wings", up=(1, 0, 0))
    rs.material(slot)
    fix_normals(ob)
    rs.sharp(ob, 50.0)
    return ob


def bonneted(s):
    """A bonneted lorry's front: radiator, bonnet, scuttle, cab with pillars and glass, front mudguards and running boards,
    lamps, bumper, starting handle, front axle. s keys (metres; y from the nose):
        y0             the radiator's front (world y)
        bon_len        radiator back to the dash;  bon_w0, bon_w1: bonnet half width at the radiator and at the dash
        bon_z0, bon_z1 bonnet bottom (side panels) and top at the radiator (it rises 3 cm to the dash)
        rad_w, rad_z0, rad_z1     radiator shell half width, bottom and top
        cab_len, cab_hw, cab_z0, waist, roof   the cab (y from the dash), half width, floor, waist, roof height
        rake           windscreen rake (degrees back from vertical)
        ya, r, track   front axle (world y), wheel radius, track;  wing_w: mudguard width
        board_y1       where the running boards end (world y)
        style          1912 | 1932
    Returns (objects, anchors, cab_back_y)."""
    o = []
    y0 = s["y0"]
    st = s.get("style", 1932)
    rad_w, rz0, rz1 = s["rad_w"], s["rad_z0"], s["rad_z1"]
    # ---- radiator: a shell with a rounded top, the core recessed behind vertical slats, a cap and a badge
    shell_slot = CH if st >= 1928 else "m_brass"
    o.append(rs.plate([(-rad_w, rz0, 0.02), (rad_w, rz0, 0.02), (rad_w, rz1 - 0.08, 0.0), (rad_w * 0.75, rz1, 0.0), (-rad_w * 0.75, rz1, 0.0), (-rad_w, rz1 - 0.08, 0.0)], 0.10,
                      shell_slot, "-Y", y0, name="radiator_shell", part="grille", chamfer=0.012, grid=0.0))
    o += R.grille(-rad_w + 0.045, rad_w - 0.045, rz0 + 0.05, rz1 - 0.07, y0 - 0.006, -1, 13 if st >= 1928 else 0, CH if st >= 1928 else NB, NB, "radiator_core", vertical=True, r=0.015)
    if st < 1928:                        # an early honeycomb core: just dark, behind the brass
        pass
    o.append(rs.revolve([(0, 0), (0.035, 0), (0.035, 0.03), (0.02, 0.05), (0, 0.055)], "Z", (0, y0 + 0.05, rz1), 12, shell_slot, "radiator_cap", "grille"))
    o.append(rs.revolve(rs.disc_profile(0.045, -0.01, 0.006), "Y", (0, y0 - 0.006, rz1 - 0.13), 14, "m_brass", "badge", "grille"))
    # ---- bonnet: rounded top corners, a hinge along the middle, louvres in the sides
    bl, bw0, bw1 = s["bon_len"], s["bon_w0"], s["bon_w1"]
    bz0, bz1 = s["bon_z0"], s["bon_z1"]
    yb0, yb1 = y0 + 0.10, y0 + 0.10 + bl
    secs = []
    for t in np.linspace(0, 1, 6):
        secs.append((yb0 + t * bl, rrect(bw0 + (bw1 - bw0) * t, bz0, bz1 + 0.03 * t, 0.09, 0.005)))
    bon = loft("bonnet", secs, P1)
    o.append(bon)
    o.append(rs.tube([(0, yb0 + 0.02, bz1 + 0.004), (0, yb1 - 0.02, bz1 + 0.034)], 0.008, P1, 6, name="bonnet_hinge", part="body"))
    for sx in (-1, 1):
        for k in range(s.get("louvres", 8)):
            yy = yb0 + 0.20 + k * (bl - 0.40) / max(s.get("louvres", 8) - 1, 1)
            x = sx * (bw0 + (bw1 - bw0) * (yy - yb0) / bl + 0.004)
            o.append(rs.box(min(x, x + sx * 0.012), max(x, x + sx * 0.012), yy - 0.012, yy + 0.012, bz0 + 0.22, bz1 - 0.12, P1, 0.004, "louvre", "body"))
            o.append(rs.box(min(x - sx * 0.004, x), max(x - sx * 0.004, x), yy + 0.012, yy + 0.020, bz0 + 0.22, bz1 - 0.12, NB, 0.0, "louvre_slot", "body"))
        o.append(rs.tube([(sx * (bw0 + 0.003), yb0 + 0.03, bz1 - 0.10), (sx * (bw1 + 0.003), yb1 - 0.03, bz1 - 0.08)], 0.006, P1, 5, name="bonnet_seam_ridge", part="body"))
        o.append(rs.box(sx * (bw0 + 0.005), sx * (bw0 + 0.025) if sx > 0 else -(bw0 + 0.005), yb0 + bl * 0.5 - 0.04, yb0 + bl * 0.5 + 0.04, bz0 + 0.12, bz0 + 0.18, CH, 0.004, "bonnet_catch",
                        "body") if sx > 0 else rs.box(-(bw0 + 0.025), -(bw0 + 0.005), yb0 + bl * 0.5 - 0.04, yb0 + bl * 0.5 + 0.04, bz0 + 0.12, bz0 + 0.18, CH, 0.004, "bonnet_catch", "body"))
    # valance under the bonnet down to the chassis (dark: the engine shows below)
    o.append(rs.box(-bw0 + 0.03, bw0 - 0.03, y0 + 0.08, yb1, s["chassis_z1"] - 0.02, bz0 + 0.01, NB, 0.004, "valance", "body"))
    # ---- scuttle: from the bonnet to the cab's full width
    cl, chw, cz0, waist, roof = s["cab_len"], s["cab_hw"], s["cab_z0"], s["waist"], s["roof"]
    ys0 = yb1
    yc0 = ys0 + s.get("scuttle", 0.22)
    secs = []
    for t in np.linspace(0, 1, 5):
        e = t * t * (3 - 2 * t)
        w = bw1 + (chw - bw1) * e
        secs.append((ys0 + (yc0 - ys0) * t, rrect(w, cz0 if t > 0.2 else bz0, bz1 + 0.03 + (waist - bz1 - 0.03) * e, 0.09 - 0.05 * e, 0.01)))
    o.append(loft("scuttle", secs, P1))
    if s.get("no_cab"):
        return _bonnet_front_rest(o, s, y0, rad_w, rz0, st, yc0)
    # ---- the cab: lower panels, pillars, glass set back, a roof with a peak
    yc1 = yc0 + cl
    o.append(rs.box(-chw, chw, yc0, yc1, cz0, waist, P1, 0.025, "cab_lower", "body"))
    o.append(rs.box(-chw - 0.012, chw + 0.012, yc0 - 0.01, yc1 + 0.01, waist - 0.035, waist + 0.0, P2, 0.008, "waist_rail", "trim"))
    rake = math.radians(s.get("rake", 6.0))
    zr = roof - 0.05
    dy = (zr - waist) * math.tan(rake)
    pw = 0.065
    # pillars: A (raked), B (door shut), C (rear corner)
    yB = yc0 + s.get("door", 0.82)
    for sx in (-1, 1):
        xo = sx * (chw - pw / 2)
        o.append(rs.bar([(xo, yc0 + 0.03, waist), (xo, yc0 + 0.03 + dy, zr)], pw, pw, P1, 0.008, "a_pillar", "body", up=(1, 0, 0)))
        o.append(rs.bar([(xo, yB, waist), (xo, yB, zr)], pw, 0.06, P1, 0.008, "b_pillar", "body", up=(1, 0, 0)))
        o.append(rs.bar([(xo, yc1 - 0.035, waist), (xo, yc1 - 0.035, zr)], pw, pw, P1, 0.008, "c_pillar", "body", up=(1, 0, 0)))
        if s.get("open_sides"):         # an early cab: a roof on pillars, open sides, a side screen half way up
            o.append(rs.box(min(sx * (chw - 0.03), sx * chw), max(sx * (chw - 0.03), sx * chw), yc0 + 0.05, yB - 0.03, waist, waist + 0.04, P1, 0.004, "cab_side_rail", "body"))
            continue
        # side glass between A and B (the door's drop light) and between B and C, set 3 cm in
        xg = sx * (chw - 0.035)
        o.append(rs.plate([(yc0 + 0.06 + dy * 0.5, waist + 0.02, 0.02), (yB - 0.035, waist + 0.02, 0.02), (yB - 0.035, zr - 0.03, 0.02), (yc0 + 0.06 + dy, zr - 0.03, 0.02)], 0.012, GLC,
                          "+X" if sx > 0 else "-X", xg, name="door_glass", part="glass", chamfer=0.002, grid=0.0))
        if yc1 - yB > 0.25:
            o.append(rs.plate([(yB + 0.035, waist + 0.02, 0.02), (yc1 - 0.07, waist + 0.02, 0.02), (yc1 - 0.07, zr - 0.03, 0.02), (yB + 0.035, zr - 0.03, 0.02)], 0.012, GLC,
                              "+X" if sx > 0 else "-X", xg, name="quarter_glass", part="glass", chamfer=0.002, grid=0.0))
        # the door: shut lines, a handle, hinges, and the cab step
        o.append(rs.tube([(sx * (chw + 0.002), yB - 0.01, cz0 + 0.04), (sx * (chw + 0.002), yB - 0.01, waist - 0.04)], 0.004, NB, 5, name="door_shut", part="seams"))
        o.append(rs.tube([(sx * (chw + 0.002), yc0 + 0.05, cz0 + 0.04), (sx * (chw + 0.002), yc0 + 0.05, waist - 0.04)], 0.004, NB, 5, name="door_hinge_line", part="seams"))
        o.append(rs.tube([(sx * (chw + 0.002), yc0 + 0.05, cz0 + 0.03), (sx * (chw + 0.002), yB - 0.01, cz0 + 0.03)], 0.004, NB, 5, name="door_foot", part="seams"))
        o.append(rs.bar([(sx * (chw + 0.006), yB - 0.16, waist - 0.10), (sx * (chw + 0.02), yB - 0.12, waist - 0.10), (sx * (chw + 0.02), yB - 0.04, waist - 0.10)], 0.014, 0.02, CH, 0.003,
                        "door_handle", "trim", up=(0, 0, 1)))
        for zz in (cz0 + 0.18, waist - 0.18):
            o.append(rs.box(min(sx * chw, sx * (chw + 0.018)), max(sx * chw, sx * (chw + 0.018)), yc0 + 0.03, yc0 + 0.10, zz - 0.03, zz + 0.03, NB, 0.003, "hinge", "trim"))
        # a mirror on an arm from the A pillar
        xm = sx * (chw + 0.16)
        o.append(rs.tube([(sx * chw, yc0 + 0.1, waist + 0.15), (xm, yc0 + 0.02, waist + 0.25)], 0.009, NB, 6, name="mirror_arm", part="mirrors"))
        mh = rs.revolve([(0, -0.02), (0.075, -0.015), (0.08, 0.0), (0.07, 0.012), (0, 0.016)], "Y", (xm, yc0, waist + 0.27), 16, NB, "mirror_head", "mirrors")
        o.append(mh)
    # windscreen: two panes in a frame, raked; the centre bar
    for sx in (-1, 1):
        x0, x1 = sorted((sx * 0.025, sx * (chw - pw)))
        g = rs.plate([(x0, waist + 0.03, 0.025), (x1, waist + 0.03, 0.025), (x1, zr - 0.04, 0.025), (x0, zr - 0.04, 0.025)], 0.012, GLC, "-Y", yc0 + 0.06, name="windscreen", part="glass",
                     chamfer=0.002, grid=0.0)
        rs.rot(g, "X", -math.degrees(rake), (0, yc0 + 0.06, waist))
        o.append(g)
    cb = rs.bar([(0, yc0 + 0.04, waist), (0, yc0 + 0.04 + dy, zr)], 0.05, 0.04, P1, 0.006, "screen_centre", "body", up=(1, 0, 0))
    o.append(cb)
    o.append(rs.box(-chw, chw, yc0 + 0.0, yc0 + 0.07, waist - 0.01, waist + 0.05, P1, 0.01, "scuttle_top", "body"))
    # back wall above the waist, with a small window
    o.append(rs.box(-chw + 0.02, chw - 0.02, yc1 - 0.06, yc1, waist, zr, P1, 0.01, "cab_back", "body"))
    o.append(rs.plate([(-0.42, waist + 0.14, 0.03), (0.42, waist + 0.14, 0.03), (0.42, zr - 0.10, 0.03), (-0.42, zr - 0.10, 0.03)], 0.01, GLC, "+Y", yc1 + 0.006, name="back_glass",
                      part="glass", chamfer=0.002, grid=0.0))
    # the roof: cambered, a peak over the windscreen, drip rails
    pk = s.get("peak", 0.12)
    roof_ob = rs.plate([(-chw - 0.03, zr, 0.0), (chw + 0.03, zr, 0.0), (chw + 0.03, zr + 0.04, 0.0), (chw * 0.6, roof + 0.03, 0.0), (-chw * 0.6, roof + 0.03, 0.0), (-chw - 0.03, zr + 0.04, 0.0)],
                       cl + pk + 0.04, P1, "-Y", yc0 - pk, name="cab_roof", part="roof", chamfer=0.015, grid=0.25)
    o.append(roof_ob)
    for sx in (-1, 1):
        o.append(rs.tube([(sx * (chw + 0.035), yc0 - pk + 0.05, zr + 0.01), (sx * (chw + 0.035), yc1 + 0.03, zr + 0.01)], 0.008, P1, 5, name="drip_rail", part="trim"))
    o2, a, _ = _bonnet_front_rest([], s, y0, rad_w, rz0, st, yc0)
    o += o2
    return o, a, yc1


def _bonnet_front_rest(o, s, y0, rad_w, rz0, st, yc0):
    """The bonneted front's mudguards, running boards, lamps, bumper, starting handle, front axle and springs."""
    chw, cz0, waist = s["cab_hw"], s["cab_z0"], s["waist"]
    # ---- front mudguards and running boards; lamps on a bar; the bumper; the starting handle; the front axle and springs
    ya, r, track, ww = s["ya"], s["r"], s["track"], s.get("wing_w", 0.34)
    by1 = s["board_y1"]
    zb = s.get("board_z", cz0 - 0.06)
    for sx in (-1, 1):
        x = sx * (track / 2 + 0.02)
        o.append(mudguard(ya, r, r + 0.10, x, ww, 195.0, 40.0 if s.get("boards", True) else -10.0, tail=(yc0 + 0.25, zb + 0.02) if s.get("boards", True) else None,
                          slot=s.get("wing_slot", P2), name="front_wing"))
        if s.get("boards", True):
            xa, xb = sorted((sx * (track / 2 - ww / 2 + 0.02), sx * (chw + 0.06)))
            o.append(rs.box(xa, xb, yc0 + 0.2, by1, zb - 0.03, zb, P2, 0.006, "running_board", "wings"))
            o.append(rs.box(xa + 0.02, xb - 0.02, yc0 + 0.2, by1, zb, zb + 0.008, "nosnow_rubber", 0.002, "board_mat", "wings"))
            o.append(rs.box(min(sx * (chw - 0.1), sx * (chw - 0.02)), max(sx * (chw - 0.1), sx * (chw - 0.02)), yc0 + 0.3, by1 - 0.05, zb - 0.25, zb - 0.03, NB, 0.004, "board_bracket",
                            "wings"))
        # drum headlamps on the bar between the wings and the radiator; side lamps on the wings
        lx, lz = sx * s.get("lamp_x", rad_w + 0.24), s.get("lamp_z", rz0 + 0.45)
        lr = s.get("lamp_r", 0.11)
        o.append(rs.revolve([(0, 0.0), (lr * 0.95, 0.0), (lr, 0.04), (lr, 0.17), (lr * 0.6, 0.21), (0, 0.22)], "Y", (lx, y0 + 0.02, lz), 18, P2 if st >= 1928 else "m_brass", "lamp_drum", "lamps"))
        o += R.lamp_round(lx, y0 + 0.02, lz, lr, -1, "emit_head", CH if st >= 1928 else "m_brass", "head_lamp", depth=0.02)
        o.append(rs.revolve([(0, -0.03), (0.04, -0.03), (0.045, 0.04), (0, 0.06)], "Y", (sx * (track / 2 + 0.02), ya - 0.30, r + 0.10 + r + 0.06), 10, NB, "side_lamp", "lamps"))
        o.append(rs.tube([(lx, y0 + 0.12, lz - lr - 0.02), (lx, y0 + 0.12, s["chassis_z1"])], 0.016, NB, 6, name="lamp_stem", part="lamps"))
    o.append(rs.tube([(-s.get("lamp_x", rad_w + 0.24), y0 + 0.12, s["chassis_z1"] + 0.02), (s.get("lamp_x", rad_w + 0.24), y0 + 0.12, s["chassis_z1"] + 0.02)], 0.02, NB, 8,
                     name="lamp_bar", part="lamps"))
    bz = s.get("bumper_z", s["chassis_z0"] + 0.02)
    if not s.get("no_bumper"):
        o.append(rs.box(-track / 2 - 0.10, track / 2 + 0.10, y0 - 0.20, y0 - 0.12, bz, bz + 0.13, NB if st < 1940 else CH, 0.012, "bumper", "bumpers"))
    for sx in (-1, 1):
        o.append(rs.box(sx * 0.42 - 0.035, sx * 0.42 + 0.035, y0 - 0.14, y0 + 0.3, bz + 0.01, bz + 0.11, NB, 0.006, "dumb_iron", "chassis"))
    o.append(rs.tube([(0, y0 - 0.25, rz0 - 0.05), (0, y0 - 0.12, rz0 - 0.05), (0, y0 - 0.04, rz0 + 0.04)], 0.014, "nosnow_steel", 6, name="starting_handle", part="chassis"))
    o.append(rs.box(-track / 2 + 0.12, track / 2 - 0.12, ya - 0.045, ya + 0.045, r - 0.06, r + 0.04, NB, 0.006, "front_axle_beam", "chassis"))
    for sx in (-1, 1):
        o += rs.leaf_spring(ya, s["chassis_z0"], 1.0, 6, sx * 0.42, 0.07, "front_spring", NB, 0.05, 0.012)
    a = {"light_head_l": (-s.get("lamp_x", rad_w + 0.24), y0 - 0.02, s.get("lamp_z", rz0 + 0.45)),
         "light_head_r": (s.get("lamp_x", rad_w + 0.24), y0 - 0.02, s.get("lamp_z", rz0 + 0.45)),
         "indicator_fl": (-(track / 2 + 0.02), ya - 0.34, 2 * r + 0.16), "indicator_fr": (track / 2 + 0.02, ya - 0.34, 2 * r + 0.16),
         "driver": (-chw * 0.45, yc0 + 0.55, waist + 0.40), "door_l_1": (-chw, yc0 + 0.4, zb), "door_r_1": (chw, yc0 + 0.4, zb)}
    return o, a, yc0


def forward(s):
    """A forward-control cab (the driver over or ahead of the front wheels): a flat front with rounded corners in plan, a
    front apron between the wheels carrying the grille and lamps, wings over the front wheels, a split or one-piece screen,
    doors with drop lights, a roof with a peak. s keys (world y; metres):
        y0, cab_len, hw         the cab front, its length, half width
        z_floor, waist, roof    the cab sides' foot (above the wheels), the window line, the roof
        rc                      plan radius of the front corners
        apron, apron_z0         the apron's half width (between the front wheels) and its foot
        axles                   [y] of the front (steering) axles under the cab;  r, track, wing_w
        grille                  (half width, z0, z1) of the grille in the apron;  lamps: [(x, z, radius)]
        screen                  "split" | "one" | "wrap";  rake (degrees)
        style                   1948 | 1962 | 1985 | 2000 | 2045
    Returns (objects, anchors, cab_back_y)."""
    o = []
    st = s.get("style", 1948)
    y0, cl, hw = s["y0"], s["cab_len"], s["hw"]
    zf, waist, roof = s["z_floor"], s["waist"], s["roof"]
    rc = s.get("rc", 0.18)
    y1 = y0 + cl
    rake = math.radians(s.get("rake", 4.0))
    dyr = (roof - waist) * math.tan(rake)
    # the lower cab: a slab whose plan has rounded front corners
    plan = [(-hw, y1, 0.02), (-hw, y0, rc), (hw, y0, rc), (hw, y1, 0.02)]
    o.append(rs.plate(plan, waist - zf, P1, "+Z", waist, name="cab_lower", part="body", chamfer=0.02, grid=0.3))
    # the apron between the wheels: grille and lamps
    ap, az0 = s["apron"], s["apron_z0"]
    o.append(rs.box(-ap, ap, y0, y0 + 0.55, az0, zf + 0.02, P1, 0.02, "apron", "body"))
    gx, gz0, gz1 = s["grille"]
    if st < 1975:
        o.append(rs.plate([(-gx - 0.04, gz0 - 0.04, 0.03), (gx + 0.04, gz0 - 0.04, 0.03), (gx + 0.04, gz1 + 0.04, 0.03), (-gx - 0.04, gz1 + 0.04, 0.03)], 0.03, CH if st < 1960 else P2, "-Y",
                          y0 - 0.02, name="grille_surround", part="grille", chamfer=0.006, grid=0.0))
        o += R.grille(-gx, gx, gz0, gz1, y0 - 0.025, -1, 9 if st < 1960 else 6, CH if st < 1960 else NB, NB, "grille", vertical=st < 1960, r=0.02)
    else:
        o += R.grille(-gx, gx, gz0, gz1, y0 - 0.006, -1, 5, "m_car_trim", NB, "grille", vertical=False, r=0.02)
    if st < 1975:                                             # a badge over the grille, a chrome strip across the cab's front
        o.append(rs.revolve(rs.disc_profile(0.07, -0.012, 0.004), "Y", (0, y0 - 0.03, gz1 + 0.12), 18, CH, "badge", "grille"))
        for sx in (-1, 1):
            o.append(rs.bar([(sx * 0.12, y0 - 0.006, waist - 0.16), (sx * (hw - rc * 0.8), y0 - 0.006 + 0.0, waist - 0.16)], 0.012, 0.025, CH, 0.003, "front_strip", "trim",
                            up=(0, 0, 1)))
    if s.get("lamps_on_wings"):                               # drum lamps standing on the front wings
        lx_, lz_, lr_ = s["lamps"][0]
        for sx in (-1, 1):
            ya_ = s["axles"][0]
            cx = sx * (s["track"] / 2 + 0.03)
            ztop = s["r"] * 2 + 0.13
            o.append(rs.revolve([(0, 0.0), (lr_ * 0.95, 0.0), (lr_, 0.04), (lr_, 0.16), (lr_ * 0.6, 0.20), (0, 0.21)], "Y", (cx, ya_ - 0.30, ztop + lr_ + 0.03), 16, CH, "lamp_drum",
                                "lamps"))
            o += R.lamp_round(cx, ya_ - 0.30, ztop + lr_ + 0.03, lr_, -1, "emit_head", CH, "head_lamp", depth=0.02)
            o.append(rs.tube([(cx, ya_ - 0.20, ztop - 0.03), (cx, ya_ - 0.20, ztop + 0.05)], 0.02, NB, 6, name="lamp_stem", part="lamps"))
        s = dict(s, lamps=[(abs(s["track"] / 2 + 0.03), ztop + lr_ + 0.03, lr_)], _lamps_done=True)
    for (lx, lz, lr) in ([] if s.get("_lamps_done") else s.get("lamps", [])):
        for sx in (-1, 1):
            if st < 1975:
                o += R.lamp_round(sx * lx, y0 - 0.005, lz, lr, -1, "emit_head", CH, "head_lamp", depth=0.04)
            else:
                x0_, x1_ = sorted((sx * (lx - lr * 1.4), sx * (lx + lr * 1.4)))
                o += R.lamp_rect(x0_, x1_, lz - lr * 0.7, lz + lr * 0.7, y0, -1, "emit_head", 0.025, "head_lamp", bezel="m_car_trim", r=0.02)
    for sx in (-1, 1):
        o += R.lamp_rect(min(sx * (hw - 0.22), sx * (hw - 0.06)), max(sx * (hw - 0.22), sx * (hw - 0.06)), zf + 0.06, zf + 0.14, y0 + 0.06, -1, "emit_indicator", 0.02, "indicator_f", bezel=NB)
    # pillars and glass; the screen
    pw = 0.07
    yB = y0 + s.get("door", 1.0)
    for sx in (-1, 1):
        xo = sx * (hw - pw / 2)
        o.append(rs.bar([(xo, y0 + rc * 0.6, waist), (xo, y0 + rc * 0.6 + dyr, roof - 0.06)], pw, pw, P1, 0.008, "a_pillar", "body", up=(1, 0, 0)))
        o.append(rs.bar([(xo, yB, waist), (xo, yB, roof - 0.06)], pw, 0.06, P1, 0.008, "b_pillar", "body", up=(1, 0, 0)))
        o.append(rs.bar([(xo, y1 - 0.035, waist), (xo, y1 - 0.035, roof - 0.06)], pw, pw, P1, 0.008, "c_pillar", "body", up=(1, 0, 0)))
        xg = sx * (hw - 0.035)
        o.append(rs.plate([(y0 + rc * 0.6 + 0.05 + dyr * 0.3, waist + 0.03, 0.02), (yB - 0.035, waist + 0.03, 0.02), (yB - 0.035, roof - 0.10, 0.02), (y0 + rc * 0.6 + 0.05 + dyr, roof - 0.10, 0.02)],
                          0.012, GLC, "+X" if sx > 0 else "-X", xg, name="door_glass", part="glass", chamfer=0.002, grid=0.0))
        if y1 - yB > 0.30:
            o.append(rs.plate([(yB + 0.035, waist + 0.03, 0.02), (y1 - 0.08, waist + 0.03, 0.02), (y1 - 0.08, roof - 0.10, 0.02), (yB + 0.035, roof - 0.10, 0.02)], 0.012, GLC,
                              "+X" if sx > 0 else "-X", xg, name="quarter_glass", part="glass", chamfer=0.002, grid=0.0))
        o.append(rs.tube([(sx * (hw + 0.002), yB - 0.01, zf + 0.05), (sx * (hw + 0.002), yB - 0.01, waist - 0.03)], 0.004, NB, 5, name="door_shut", part="seams"))
        o.append(rs.tube([(sx * (hw + 0.002), y0 + rc + 0.05, zf + 0.05), (sx * (hw + 0.002), y0 + rc + 0.05, waist - 0.03)], 0.004, NB, 5, name="door_front", part="seams"))
        o.append(rs.bar([(sx * (hw + 0.006), yB - 0.18, waist - 0.12), (sx * (hw + 0.02), yB - 0.14, waist - 0.12), (sx * (hw + 0.02), yB - 0.05, waist - 0.12)], 0.014, 0.02,
                        CH if st < 1975 else "m_car_trim", 0.003, "door_handle", "trim", up=(0, 0, 1)))
        # steps up to the door, behind the front wheel
        for k, zz in enumerate((zf - 0.35, zf - 0.70)):
            o.append(rs.box(min(sx * (hw - 0.30), sx * (hw - 0.02)), max(sx * (hw - 0.30), sx * (hw - 0.02)), yB - 0.42, yB - 0.08, zz - 0.03, zz, NB if st < 1975 else "nosnow_steel", 0.004,
                            "cab_step", "body"))
        # mirrors on arms
        xm = sx * (hw + 0.22)
        o.append(rs.tube([(sx * hw, y0 + 0.25, waist + 0.10), (xm, y0 + 0.10, waist + 0.20), (xm, y0 + 0.10, waist + 0.45)], 0.012, NB, 6, name="mirror_arm", part="mirrors"))
        if st < 1975:
            o.append(rs.revolve([(0, -0.02), (0.09, -0.015), (0.095, 0.0), (0.08, 0.012), (0, 0.016)], "Y", (xm, y0 + 0.08, waist + 0.40), 16, NB, "mirror_head", "mirrors"))
        else:
            o.append(rs.box(xm - 0.10, xm + 0.10, y0 + 0.06, y0 + 0.12, waist + 0.10, waist + 0.55, "m_car_trim", 0.02, "mirror_head", "mirrors"))
    # the screen: two panes and a centre bar (split), or one; raked from the waist
    if s.get("screen", "split") == "split":
        panes = [(-hw + rc * 0.6 + 0.02, -0.03), (0.03, hw - rc * 0.6 - 0.02)]
    else:
        panes = [(-hw + rc * 0.6 + 0.02, hw - rc * 0.6 - 0.02)]
    for (x0_, x1_) in panes:
        g = rs.plate([(x0_, waist + 0.04, 0.03), (x1_, waist + 0.04, 0.03), (x1_, roof - 0.10, 0.03), (x0_, roof - 0.10, 0.03)], 0.012, GLC, "-Y", y0 + 0.05, name="windscreen", part="glass",
                     chamfer=0.002, grid=0.0)
        rs.rot(g, "X", -math.degrees(rake), (0, y0 + 0.05, waist))
        o.append(g)
    o.append(rs.box(-hw + rc * 0.5, hw - rc * 0.5, y0 + 0.0, y0 + 0.08, waist - 0.02, waist + 0.05, P1, 0.01, "screen_sill", "body"))
    if s.get("screen", "split") == "split":
        o.append(rs.bar([(0, y0 + 0.035, waist), (0, y0 + 0.035 + dyr, roof - 0.06)], 0.05, 0.04, P1, 0.006, "screen_centre", "body", up=(1, 0, 0)))
    o.append(rs.box(-hw + rc * 0.5, hw - rc * 0.5, y0 + dyr - 0.02, y0 + dyr + 0.08, roof - 0.12, roof - 0.04, P1, 0.01, "screen_header", "body"))
    # wipers
    for xx in (-0.45, 0.35):
        o.append(rs.tube([(xx, y0 + 0.02, waist + 0.06), (xx + 0.28, y0 + 0.02 + 0.03, waist + 0.40)], 0.006, NB, 5, name="wiper", part="wipers"))
    # back wall above the waist with a small window
    o.append(rs.box(-hw + 0.02, hw - 0.02, y1 - 0.06, y1, waist, roof - 0.06, P1, 0.01, "cab_back", "body"))
    o.append(rs.plate([(-0.40, waist + 0.12, 0.03), (0.40, waist + 0.12, 0.03), (0.40, roof - 0.16, 0.03), (-0.40, roof - 0.16, 0.03)], 0.01, GLC, "+Y", y1 + 0.006, name="back_glass",
                      part="glass", chamfer=0.002, grid=0.0))
    # the roof: the plan of the cab, a peak over the screen, rounded edges
    pk = s.get("peak", 0.10)
    rplan = [(-hw - 0.02, y1 + 0.02, 0.02), (-hw - 0.02, y0 - pk + dyr, rc + 0.02), (hw + 0.02, y0 - pk + dyr, rc + 0.02), (hw + 0.02, y1 + 0.02, 0.02)]
    o.append(rs.plate(rplan, 0.10, P1, "+Z", roof + 0.04, name="cab_roof", part="roof", chamfer=0.045, grid=0.3))
    if st >= 1985:                                            # a sun visor, a roof marker strip
        o.append(rs.box(-hw + 0.1, hw - 0.1, y0 - 0.14 + dyr, y0 + dyr, roof - 0.12, roof - 0.08, "m_car_trim", 0.01, "sun_visor", "body"))
    # wings over the front wheels and the front bumper
    r, track, ww = s["r"], s["track"], s.get("wing_w", 0.36)
    for ya in s["axles"]:
        for sx in (-1, 1):
            x = sx * (track / 2 + 0.03)
            o.append(mudguard(ya, r, r + 0.09, x, ww, 200.0, -15.0, slot=P2 if st < 1975 else "m_car_trim", name="front_wing", crown=0.04))
    bz = s.get("bumper_z", 0.55)
    o.append(rs.box(-hw + 0.02, hw - 0.02, y0 - 0.16, y0 - 0.02, bz, bz + 0.20, NB if st < 1975 else "m_car_trim", 0.02, "bumper", "bumpers"))
    a = {"light_head_l": (-s["lamps"][0][0], y0 - 0.03, s["lamps"][0][1]) if s.get("lamps") else (-0.7, y0 - 0.03, 0.9),
         "light_head_r": (s["lamps"][0][0], y0 - 0.03, s["lamps"][0][1]) if s.get("lamps") else (0.7, y0 - 0.03, 0.9),
         "indicator_fl": (-(hw - 0.14), y0 + 0.04, zf + 0.10), "indicator_fr": (hw - 0.14, y0 + 0.04, zf + 0.10),
         "driver": (-hw * 0.5, y0 + 0.65, waist + 0.40), "door_l_1": (-hw, yB - 0.25, zf - 0.7), "door_r_1": (hw, yB - 0.25, zf - 0.7)}
    return o, a, y1
