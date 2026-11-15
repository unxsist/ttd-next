"""Dock cranes: crane_dock_1880_a, crane_dock_1955_a, crane_container_1975_a (category building), each with moving parts.

    tools/buildpc/bl.sh ships art/blender/ships/cranes.py [-- --only=crane_dock_1880_a] [--noexport]
    blender -b --factory-startup --python art/blender/ships/cranes.py -- --local --only=crane_dock_1880_a

Origins on the quay surface. Place them at a quay's `crane_*` anchor; the jib reaches out over the water toward -Y.

crane_dock_1880_a: a steam crane of the Fairbairn kind: a stone plinth with a cast-iron pedestal (the body) and the slewing
part `_slew` (kind rotor, axis Z, origin on the slewing axis at the pedestal's top): the great curved jib of riveted plate, the
timber machinery house with its boiler chimney, the counterweight box, the chain and hook.
crane_dock_1955_a: an electric level-luffing crane on a portal that straddles the quay's two rails (6 m gauge): the portal
and its travelling bogies are the body; `_slew` (rotor Z) is the machinery house, the A-frame and the luffed lattice jib.
crane_container_1975_a: a ship-to-shore container gantry: legs on the quay's rails, 16 m apart along the quay (two quay
tiles), the boom out over the water 30 m beyond the quay's edge; `_trolley` (kind slide, axis Y, travel -34 .. +4 m) runs
along the boom with its spreader hanging below.
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import ww  # noqa: E402
import sk  # noqa: E402
import numpy as np  # noqa: E402
import rs  # noqa: E402

YEL, BLK, GREY, WHITE, RED = "m_ship_yellow", "m_ship_black", "m_ship_grey", "m_ship_white", "m_ship_red"
IRONP = "m_iron_paint"


def lattice(p0, p1, w, h, slot, bays=10, name="lattice", up=(0, 0, 1)):
    """A box lattice boom between p0 and p1: four chords, and diagonal lacing on its four faces."""
    P0, P1 = np.array(p0, float), np.array(p1, float)
    ax = P1 - P0
    L = np.linalg.norm(ax)
    ax /= L
    u = np.array(up, float)
    u = u - ax * np.dot(u, ax)
    u /= np.linalg.norm(u)
    v = np.cross(ax, u)
    o = []
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    for (a, b) in corners:
        off = v * (w / 2) * a + u * (h / 2) * b
        o.append(rs.tube([tuple(P0 + off), tuple(P1 + off * 0.55)], 0.06, slot, 6, name=name + "_chord", part=name))
    for k in range(bays):
        t0, t1 = k / bays, (k + 1) / bays
        for (a0, b0), (a1, b1) in zip(corners, corners[1:] + corners[:1]):
            s0 = 1 - 0.45 * t0
            s1 = 1 - 0.45 * t1
            q0 = P0 + ax * L * t0 + (v * (w / 2) * a0 + u * (h / 2) * b0) * s0
            q1 = P0 + ax * L * t1 + (v * (w / 2) * a1 + u * (h / 2) * b1) * s1
            o.append(rs.tube([tuple(q0), tuple(q1)], 0.03, slot, 5, name=name + "_lace", part=name))
    return o


def taper_box(pts, w0, w1, h0, h1, slot, name="girder", part=None):
    """A box girder swept along a 3D path in the YZ plane, tapering from (w0, h0) to (w1, h1); w across X, h in the plane."""
    P = np.array(pts, float)
    n = len(P)
    V, F = [], []
    for i in range(n):
        t = i / (n - 1)
        T = P[min(i + 1, n - 1)] - P[max(i - 1, 0)]
        T /= np.linalg.norm(T)
        X = np.array([1.0, 0.0, 0.0])
        N = np.cross(T, X)
        w, h = w0 + (w1 - w0) * t, h0 + (h1 - h0) * t
        for (a, b) in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            V.append(tuple(P[i] + X * a * w / 2 + N * b * h / 2))
    for i in range(n - 1):
        for k in range(4):
            k1 = (k + 1) % 4
            F.append((4 * i + k, 4 * i + k1, 4 * (i + 1) + k1, 4 * (i + 1) + k))
    F.append((3, 2, 1, 0))
    F.append(tuple(4 * (n - 1) + k for k in range(4)))
    ob = rs.mesh(name, V, F, slot, part or name, True)
    rs.recalc(ob)
    rs.sharp(ob, 30.0)
    return ob


def hook(x, y, z_top, drop, slot=BLK):
    o = [rs.tube([(x, y, z_top), (x, y, z_top - drop)], 0.025, sk.IRON, 4, name="hook_chain", part="hook")]
    o.append(sk.box(x - 0.18, x + 0.18, y - 0.12, y + 0.12, z_top - drop - 0.5, z_top - drop, slot, 0.02, "hook_block", "hook", grid=0))
    o.append(rs.tube([(x, y, z_top - drop - 0.5), (x, y, z_top - drop - 0.8), (x + 0.12, y, z_top - drop - 0.9), (x + 0.15, y, z_top - drop - 0.75)], 0.03, sk.IRON, 6,
                     name="hook", part="hook", fillet=0.05))
    return o


def crane_1880():
    body = []
    body.append(sk.box(-1.6, 1.6, -1.6, 1.6, -0.2, 0.5, "m_ashlar", 0.03, "plinth", "base", grid=0.8))
    body.append(sk.box(-1.7, 1.7, -1.7, 1.7, 0.45, 0.6, "m_ashlar_trim", 0.02, "plinth_cap", "base", grid=0.8))
    body.append(rs.revolve([(0, 0.6), (0.85, 0.6), (0.85, 0.75), (0.6, 0.9), (0.5, 2.0), (0.62, 2.1), (0.62, 2.2), (0, 2.2)], "Z", (0, 0, 0), 24, IRONP, "pedestal", "base"))
    zs = 2.2
    slew = []
    # the machinery house: timber boarded, a pitched roof, a boiler chimney, set behind the slewing axis
    slew.append(sk.box(-1.25, 1.25, -0.3, 2.6, 0.0, 2.3, "m_timber_dark", 0.03, "house", "house", grid=0.8))
    slew.append(rs.plate([(-1.45, 2.3), (1.45, 2.3), (0.0, 3.1)], 3.2, "m_iron", "+Y", 2.75, name="roof", part="house", chamfer=0.01, grid=0.8))
    slew.append(sk.box(0.2, 1.0, 2.6, 2.62, 0.7, 1.9, "m_timber_oak", 0.01, "door", "house", grid=0))
    slew.append(rs.revolve([(0, 0), (0.16, 0), (0.15, 2.6), (0.2, 2.65), (0.2, 2.75), (0, 2.75)], "Z", (0.6, 1.8, 2.6), 12, BLK, "chimney", "house"))
    slew.append(sk.box(-1.1, 1.1, 2.6, 3.4, 0.0, 1.4, IRONP, 0.04, "counterweight", "house", grid=0.6))
    # the jib: a riveted box girder of plates, rising from the slewing frame in front of the house and curving out over the
    # water (a quarter ellipse), tapering toward its head; flanges and rivet strips along its edges
    JIB = "m_ship_oxide"
    pts = [(0.0, -0.75 - 8.6 * (1 - math.cos(t)), -0.2 + 9.2 * math.sin(t)) for t in np.linspace(0.0, math.pi / 2 * 0.97, 24)]
    tip = pts[-1]
    slew.append(taper_box(pts, 0.62, 0.34, 1.15, 0.5, JIB, "jib", "jib"))
    for sx in (-1, 1):
        for sb in (-1, 1):
            edge = []
            for i, p in enumerate(pts):
                t = i / (len(pts) - 1)
                P = np.array(p)
                T = np.array(pts[min(i + 1, len(pts) - 1)]) - np.array(pts[max(i - 1, 0)])
                T /= np.linalg.norm(T)
                N = np.cross(T, np.array([1.0, 0.0, 0.0]))
                w, h = 0.62 + (0.34 - 0.62) * t, 1.15 + (0.5 - 1.15) * t
                edge.append(tuple(P + np.array([sx * (w / 2 + 0.012), 0, 0]) + N * sb * (h / 2 - 0.03)))
            slew.append(rs.tube(edge, 0.025, JIB, 5, name="jib_angle", part="jib"))
    # the frame that carries the jib's foot, the tie back to the house, the head's sheave
    slew.append(sk.box(-0.55, 0.55, -1.4, 0.2, -0.3, 0.5, JIB, 0.02, "jib_foot", "jib", grid=0))
    slew.append(rs.tube([(0.0, 0.2, 1.2), (0.0, -2.6, 6.0)], 0.06, sk.IRON, 6, name="tie", part="jib"))
    slew.append(rs.revolve([(0, -0.18), (0.32, -0.18), (0.32, 0.18), (0, 0.18)], "X", (0.0, tip[1] - 0.15, tip[2] - 0.05), 16, IRONP, "jib_sheave", "jib"))
    tip = (tip[0], tip[1] + 0.35, tip[2] + 0.4)
    slew += hook(0.0, tip[1] - 0.6, tip[2] - 0.4, 6.0)
    return body, slew, {"axis": [0, 0, 1], "at": [0.0, 0.0, zs]}, None, {"smoke": [0.6, 1.8, zs + 5.35], "hook": [0.0, tip[1] - 0.6, tip[2] - 7.2]}


def crane_1955():
    body = []
    rails = (-2.6, 3.4)
    yc = sum(rails) / 2
    for y in rails:
        for x in (-2.6, 2.6):
            body.append(sk.box(x - 0.9, x + 0.9, y - 0.35, y + 0.35, 0.0, 0.9, YEL, 0.03, "bogie", "portal", grid=0.6))
            for dx in (-0.5, 0.5):
                body.append(rs.revolve([(0, -0.08), (0.32, -0.08), (0.32, 0.08), (0, 0.08)], "Y", (x + dx, y - 0.37, 0.33), 14, BLK, "wheel", "portal"))
            body.append(rs.bar([(x, y, 0.9), (x * 0.45, yc + (y - yc) * 0.35, 7.2)], 0.55, 0.55, YEL, 0.02, "leg", "portal", up=(0, 0, 1)))
    body.append(sk.box(-1.9, 1.9, yc - 2.2, yc + 2.2, 7.0, 7.6, YEL, 0.04, "portal_top", "portal", grid=0.8))
    body.append(rs.revolve([(0, 7.6), (1.5, 7.6), (1.5, 8.0), (0, 8.0)], "Z", (0, yc, 0), 28, BLK, "slew_ring", "portal"))
    zs = 8.0
    slew = []
    slew.append(sk.box(-1.6, 1.6, -1.2, 3.4, 0.0, 3.2, YEL, 0.05, "machinery", "house", grid=0.8))
    slew.append(sk.box(-1.65, 1.65, -1.25, 3.45, 3.2, 3.35, GREY, 0.02, "machinery_roof", "house", grid=0.8))
    slew.append(sk.box(-1.4, -0.2, -2.6, -1.2, 1.2, 3.0, YEL, 0.03, "cab", "house", grid=0))
    slew += sk.window_row_y(-2.6, -1.3, -0.3, 1.9, 2.8, 2, toward=-1, frame=YEL, gap=0.08, r=0.03)
    slew += sk.window_row(-1.4, -2.5, -1.3, 1.9, 2.8, 1, side=-1, frame=YEL, gap=0.1, r=0.03)
    # A-frame and the luffed lattice jib, the level-luffing top jib (the "beak") and the counterweight on its lever
    slew.append(rs.bar([(0.0, 1.2, 3.3), (0.0, 0.2, 9.0)], 0.35, 0.35, YEL, 0.02, "aframe", "frame", up=(1, 0, 0)))
    for sx in (-1.3, 1.3):
        slew.append(rs.bar([(sx, 3.2, 3.3), (0.0, 0.2, 9.0)], 0.3, 0.3, YEL, 0.02, "aframe_leg", "frame", up=(0, 1, 0)))
    heel = (0.0, -1.2, 2.0)
    tip = (0.0, -17.5, 14.5)
    slew += lattice(heel, tip, 1.4, 1.2, YEL, bays=12, name="jib", up=(0, 0, 1))
    slew += lattice(tip, (0.0, -21.0, 13.6), 0.6, 0.7, YEL, bays=3, name="beak", up=(0, 0, 1))
    slew.append(rs.bar([(0.0, 0.2, 9.0), (0.0, -9.0, 8.65)], 0.18, 0.18, YEL, 0.01, "luff_tie", "frame", up=(1, 0, 0)))
    slew.append(rs.bar([(0.0, 0.2, 9.0), (0.0, 5.0, 6.5)], 0.25, 0.25, YEL, 0.01, "cw_lever", "frame", up=(1, 0, 0)))
    slew.append(sk.box(-0.9, 0.9, 4.6, 5.8, 5.4, 6.6, IRONP, 0.04, "counterweight", "frame", grid=0))
    slew += hook(0.0, -21.0, 13.4, 9.0)
    return body, slew, {"axis": [0, 0, 1], "at": [0.0, yc, zs]}, None, {"hook": [0.0, -21.0, zs + 13.4 - 10.0]}


def crane_1975():
    body = []
    rails = (-2.6, 3.4)
    for y in rails:
        for x in (-8.0, 8.0):
            body.append(sk.box(x - 1.6, x + 1.6, y - 0.6, y + 0.6, 0.0, 1.5, RED, 0.03, "sill_beam", "legs", grid=0.8))
            for dx in (-1.1, -0.4, 0.4, 1.1):
                body.append(rs.revolve([(0, -0.1), (0.36, -0.1), (0.36, 0.1), (0, 0.1)], "Y", (x + dx, y - 0.62, 0.38), 14, BLK, "wheel", "legs"))
            body.append(sk.box(x - 0.7, x + 0.7, y - 0.7, y + 0.7, 1.5, 30.0, RED, 0.05, "leg", "legs", grid=1.5))
    for x in (-8.0, 8.0):
        body.append(sk.box(x - 0.6, x + 0.6, rails[0] - 0.6, rails[1] + 0.6, 12.0, 13.2, RED, 0.04, "portal_tie", "legs", grid=1.5))
        body.append(rs.bar([(x, rails[0], 2.0), (x, rails[1], 12.0)], 0.4, 0.4, RED, 0.02, "diagonal", "legs", up=(1, 0, 0)))
    zb = 32.0
    for sx in (-8.0, 8.0):
        body.append(sk.box(sx - 0.8, sx + 0.8, -34.0, 14.0, zb - 2.0, zb, RED, 0.05, "girder", "boom", grid=2.0))
        body.append(sk.box(sx - 0.7, sx + 0.7, rails[0] - 0.7, rails[1] + 0.7, 30.0, zb - 2.0, RED, 0.04, "leg_head", "boom", grid=1.0))
    for y in np.arange(-33.0, 14.0, 4.0):
        body.append(sk.box(-8.0, 8.0, y - 0.3, y + 0.3, zb - 0.6, zb, RED, 0.03, "cross_tie", "boom", grid=2.0))
    # the A-frame and its forestays, the machinery house on the back reach, the walkways
    body.append(rs.bar([(-8.0, 6.0, zb), (0.0, 4.0, zb + 14.0)], 0.6, 0.6, RED, 0.02, "apex_leg", "apex", up=(0, 1, 0)))
    body.append(rs.bar([(8.0, 6.0, zb), (0.0, 4.0, zb + 14.0)], 0.6, 0.6, RED, 0.02, "apex_leg", "apex", up=(0, 1, 0)))
    for sx in (-5.0, 5.0):
        body.append(rs.tube([(sx * 0.2, 4.0, zb + 13.6), (sx, -30.0, zb)], 0.08, sk.IRON, 6, name="forestay", part="apex"))
        body.append(rs.tube([(sx * 0.2, 4.0, zb + 13.6), (sx, 13.0, zb)], 0.08, sk.IRON, 6, name="backstay", part="apex"))
    body.append(sk.box(-6.5, 6.5, 6.5, 13.5, zb, zb + 4.0, WHITE, 0.06, "machinery_house", "house", grid=1.2))
    for side in (1, -1):
        body += sk.rail([(side * 8.8, -33.0, zb), (side * 8.8, 13.5, zb)], h=1.1, posts=2.5, slot=YEL, rows=2, name="walk_rail")
    body.append(sk.box(-8.0, 8.0, rails[0] - 0.2, rails[0] + 0.2, 1.5, 1.6, YEL, 0.01, "bumper", "legs", grid=2.0) if False else None)
    # the trolley with its operator's cab hanging below, the headblock and spreader on the wire ropes
    tro = []
    tro.append(sk.box(-7.0, 7.0, -2.0, 2.0, -0.6, 1.0, YEL, 0.05, "trolley", "trolley", grid=1.2))
    tro.append(sk.box(-2.8, -0.6, -1.6, 1.0, -3.6, -0.6, WHITE, 0.05, "cab", "trolley", grid=0.8))
    tro += sk.window_row_y(-1.6, -2.7, -0.7, -3.2, -1.2, 2, toward=-1, frame=WHITE, gap=0.08, r=0.04)
    for (dx, dy) in ((-3.0, -1.0), (3.0, -1.0), (-3.0, 1.0), (3.0, 1.0)):
        tro.append(rs.tube([(dx, dy, -0.6), (dx * 0.9, dy * 1.1, -14.0)], 0.03, sk.IRON, 4, name="wire", part="trolley"))
    tro.append(sk.box(-6.2, 6.2, -1.25, 1.25, -14.6, -14.0, YEL, 0.03, "spreader", "trolley", grid=1.0))
    tro.append(sk.box(-0.8, 0.8, -1.0, 1.0, -14.0, -13.2, YEL, 0.03, "headblock", "trolley", grid=0))
    return body, tro, None, {"kind": "slide", "axis": [0, 1, 0], "at": [0.0, -20.0, zb - 2.0], "travel": [-34.0, 4.0]}, {"spreader": [0.0, -20.0, zb - 16.6]}


PIECES = {"crane_dock_1880_a": (crane_1880, 1880, (1, 1)), "crane_dock_1955_a": (crane_1955, 1955, (1, 1)), "crane_container_1975_a": (crane_1975, 1975, (2, 1))}


def build(args):
    only = str(args.get("only", "")).split(",") if args.get("only") else list(PIECES)
    for aid in only:
        ww.init()
        fn, era, fp = PIECES[aid]
        body, moving, rot, slide, anchors = fn()
        ob = sk.finish([p for p in body if p is not None], aid)
        mid = aid + ("_slew" if rot else "_trolley")
        pm = sk.part_mesh([p for p in moving if p is not None], mid)
        if rot:
            # the slewing part was built about its own axis at z = 0; the entry places it at the pedestal's top
            entry = {"mesh": mid, "kind": "rotor", "axis": rot["axis"], "at": rot["at"], "note": "slews; 0 = jib toward -Y (over the water)"}
            from mathutils import Matrix
            if rot["at"][1]:
                pass
            anchors = {k: [v[0] + rot["at"][0], v[1], v[2] + (rot["at"][2] if k != "hook" or aid != "crane_dock_1955_a" else 0.0)] for k, v in anchors.items()}
        else:
            from mathutils import Matrix
            entry = {"mesh": mid, "kind": "slide", "axis": slide["axis"], "at": slide["at"], "travel": slide["travel"], "note": "moves along the boom: y from travel[0] to travel[1]"}
        info = dict(module="crane", era=era, reach_over_water_m=abs(min(0.0, ob.bound_box[0][1])), tiles=list(fp))
        notes = f"Dock crane of about {era}: place at a quay's crane_* anchor. Moving part {mid}."
        if args.get("local") or sk.LOCAL:
            import bpy
            from mathutils import Matrix
            d = pm.copy()
            bpy.context.scene.collection.objects.link(d)
            d.matrix_world = Matrix.Translation(entry["at"])
            pm.hide_render = True
            sk.local_shot(aid, [ob, d], views=str(args.get("views", "q")).split(","))
            continue
        ww.export_building(aid, ob, parts={mid: pm}, entries=[entry], anchors=anchors, info=info, notes=notes, footprint=fp, age=0.6, ground_z=0.0,
                           dry=bool(args.get("noexport")))


if __name__ == "__main__":
    build(sk.ARGS)
