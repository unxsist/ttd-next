"""The track kit of step 1a (the notes of step 1a-land-and-track section 3), tile = 16 m.

Every part is modelled on its exact centre line. Origin: the start of the centre line on the formation (the ground
the ballast stands on), +X along the line at the start, +Y left, +Z up (Blender). The half joints are placed at the
end of a piece's core and run outward to the joint (the arc's middle); at the start of a piece the game places them
from the core's start heading backwards, so a piece's two ends are drawn the same way.

Parts (lengths along the centre line):
  track_core_straight   8 m straight              track_core_diag   3.3137 m straight
  track_h0              4 m straight               track_buffer      a buffer stop, placed with the H0 it caps
  track_h45_l / _r      22.5 degrees of radius 9.6569 m, ends at (3.6955, +-0.7350)
  track_h90_l / _r      45 degrees of radius 4 m,        ends at (2.8284, +-1.1716)
Ramp variants (straight pieces only; the land rises 5 m over a 16 m tile): the rise is spread evenly along the
part's own centre line and every cross-section stays level and vertical, so a ramp part meets a flat part (or the
next ramp part) face to face. "up" rises going outward, "dn" falls:
  track_core_straight_up / _dn   +-2.5 m over 8 m
  track_h0_up / _dn              +-1.25 m over 4 m
  track_h45_l_up/_dn, track_h45_r_up/_dn   +-1.25 m over the arc
Usage: bl.sh <label> art/blender/tiles/track.py [export] [review]
"""
import math
import os
import zlib
import sys

import numpy as np

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

T = C.TILE
R45 = 4.0 / math.tan(math.radians(22.5))      # 9.6569
R90 = 4.0                                     # 4 / tan(45)
CORE_STRAIGHT = 8.0
CORE_DIAG = T * (math.sqrt(0.5) - 0.5)        # 3.3137

# cross-section heights (metres above the formation)
BALLAST_TOP = 0.30
SLEEPER_BOT, SLEEPER_TOP = 0.22, 0.36
PLATE_TOP = 0.38
RAIL_U = 0.83                                  # rail centre from the line; inner faces 1.59 m apart
RAIL_H = 0.155
SLEEPER_LEN, SLEEPER_W, SLEEPER_STEP = 2.8, 0.24, 0.68

BALLAST = [(-2.12, -0.06), (-2.04, 0.03), (-1.64, 0.265), (-1.53, BALLAST_TOP), (-0.9, BALLAST_TOP + 0.005), (0.0, BALLAST_TOP + 0.01),
           (0.9, BALLAST_TOP + 0.005), (1.53, BALLAST_TOP), (1.64, 0.265), (2.04, 0.03), (2.12, -0.06)]
# rail section from the left foot round over the head (u across, v up from the plate), open at the foot's underside
# art-rail (day 2026-11-22): the head is crowned (a shallow arc, smooth shaded) so some part of it always faces the
# light between sun and camera: a glint runs along the rails instead of a flat grey line
RAIL = [(-0.068, 0.0), (-0.068, 0.016), (-0.02, 0.03), (-0.0155, 0.108), (-0.036, 0.117),
        (-0.037, RAIL_H - 0.011), (-0.031, RAIL_H - 0.004), (-0.018, RAIL_H - 0.001), (0.0, RAIL_H), (0.018, RAIL_H - 0.001),
        (0.031, RAIL_H - 0.004), (0.037, RAIL_H - 0.011),
        (0.036, 0.117), (0.0155, 0.108), (0.02, 0.03), (0.068, 0.016), (0.068, 0.0)]
RAIL_HEAD_EDGES = {5, 6, 7, 8, 9, 10}          # segments of RAIL drawn with the polished head (smooth shaded)

# small offsets so overlapping half joints at a junction do not flicker: the straight one wins
SINK = {"h0": 0.0, "h45_l": 0.004, "h45_r": 0.008, "h90_l": 0.012, "h90_r": 0.016, "core": 0.0}


class Path:
    """A centre line: straight of length L, or an arc of radius r turning by sign (+1 left, -1 right)."""

    def __init__(self, length, radius=None, sign=0, rise=0.0):
        self.r, self.sign, self.rise = radius, sign, rise
        self.L = length if radius is None else radius * length   # length: metres, or the angle in radians for arcs
        self.angle = 0.0 if radius is None else length

    def at(self, s):
        """(x, y, heading) at arc length s."""
        if self.r is None:
            return s, 0.0, 0.0
        a = s / self.r
        return self.r * math.sin(a), self.sign * self.r * (1 - math.cos(a)), self.sign * a

    def z(self, s):
        return self.rise * s / self.L

    def frame(self, s, a=0.0, u=0.0, v=0.0):
        """Point at along-offset a, lateral u, height v in the frame at s (the ramp rise follows s + a)."""
        x, y, h = self.at(s)
        t = np.array([math.cos(h), math.sin(h), 0.0])
        n = np.array([-math.sin(h), math.cos(h), 0.0])
        return np.array([x, y, 0.0]) + a * t + u * n + np.array([0, 0, v + self.z(min(max(s + a, 0.0), self.L))])

    def samples(self, step=1.0):
        n = max(1, int(math.ceil((self.angle and math.degrees(self.angle) / 1.5) or self.L / step)))
        if self.r is None and self.rise == 0.0:
            n = 1
        return [self.L * i / n for i in range(n + 1)]


def sweep(g, path, section, slot, closed=False, slot_of=None, sink=0.0, u0=0.0):
    """Sweeps a 2D section (u, v) along the path. Faces point out of the section's left side when walking it,
    checked below. slot_of(k) may give a slot per section segment."""
    ss = path.samples()
    rows = []
    for s in ss:
        rows.append([g.vert(path.frame(s, 0.0, u0 + u, v - sink)) for u, v in section])
    nseg = len(section) if closed else len(section) - 1
    for i in range(len(ss) - 1):
        for k in range(nseg):
            k2 = (k + 1) % len(section)
            a0, a1, b0, b1 = rows[i][k], rows[i][k2], rows[i + 1][k], rows[i + 1][k2]
            seg = math.dist(section[k], section[k2])
            uvs = [(0.0, ss[i]), (0.0, ss[i + 1]), (seg, ss[i + 1]), (seg, ss[i])]
            sl = slot_of(k) if slot_of else slot
            g.face([a0, b0, b1, a1], sl, uvs=uvs, smooth=sl == "tk_railhead")


def part(kind, rise=0.0, seed=1):
    """One part as a Geo. kind: core_straight, core_diag, h0, h45_l, h45_r, h90_l, h90_r."""
    if kind == "core_straight":
        p = Path(CORE_STRAIGHT, rise=rise)
    elif kind == "core_diag":
        p = Path(CORE_DIAG, rise=rise)
    elif kind == "h0":
        p = Path(4.0, rise=rise)
    elif kind.startswith("h45"):
        p = Path(math.radians(22.5), R45, 1 if kind.endswith("_l") else -1, rise=rise)
    else:
        p = Path(math.radians(45.0), R90, 1 if kind.endswith("_l") else -1, rise=rise)
    sink = SINK.get(kind, 0.0)
    g = C.Geo()
    sweep(g, p, BALLAST, "tk_ballast")
    for side in (-1, 1):
        sweep(g, p, RAIL, "tk_rail", sink=-PLATE_TOP, u0=side * RAIL_U,
              slot_of=lambda k: "tk_railhead" if k in RAIL_HEAD_EDGES else "tk_rail")
    # sleepers: evenly spaced with half a step at each end, so the spacing runs on across every joint
    n = max(1, round(p.L / SLEEPER_STEP))
    step = p.L / n
    rng = np.random.default_rng(zlib.crc32(kind.encode()) + seed)
    for i in range(n):
        s = (i + 0.5) * step
        tone = float(rng.uniform(0.86, 1.06))
        col = (tone, tone * 0.99, tone * 0.97)
        da = float(rng.uniform(-0.015, 0.015))
        du = float(rng.uniform(-0.02, 0.02))
        yaw = float(rng.uniform(-0.008, 0.008))
        box_on(g, p, s + da, du, (SLEEPER_W, SLEEPER_LEN, SLEEPER_TOP - SLEEPER_BOT), (SLEEPER_BOT + SLEEPER_TOP) / 2 - sink, "tk_sleeper", col, yaw)
        for side in (-1, 1):
            u = side * RAIL_U
            box_on(g, p, s, u, (0.20, 0.36, PLATE_TOP - SLEEPER_TOP), (SLEEPER_TOP + PLATE_TOP) / 2 - sink, "tk_chair")
            for jaw in (-1, 1):
                box_on(g, p, s, u + jaw * 0.055, (0.13, 0.035, 0.055), PLATE_TOP + 0.0275 - sink, "tk_chair")
    return g, p


def box_on(g, p, s, u, size, v, slot, col=(1, 1, 1), yaw=0.0):
    """A box centred at (s, u, v) in the path frame, sides along and across the line (sheared with the ramp)."""
    hx, hy, hz = size[0] / 2, size[1] / 2, size[2] / 2
    cs, sn = math.cos(yaw), math.sin(yaw)
    pts = []
    for z in (-hz, hz):
        for x, y in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)):
            a, b = x * cs - y * sn, x * sn + y * cs
            pts.append(p.frame(s, a, u + b, v + z))
    i = [g.vert(q) for q in pts]
    for q in [(4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]:
        g.face([i[k] for k in q], slot, col=col)


def buffer_stop():
    """The buffer stop at a dead end, in the H0's own frame (place it with the same transform as that H0): a timber
    beam with two buffers facing the line, iron posts and raking struts, the rails capped and the ballast closed."""
    g = C.Geo()
    p = Path(4.0)
    bx = 3.35                                   # beam centre along the line
    beam_v = PLATE_TOP + RAIL_H + 1.05          # buffer height above the rail top
    for side in (-1, 1):
        u = side * RAIL_U
        # posts
        g.box((bx + 0.18, u, (SLEEPER_TOP + beam_v + 0.25) / 2), (0.16, 0.16, beam_v + 0.25 - SLEEPER_TOP), "tk_buffer_iron")
        # raking struts from the rail to the beam's back
        a = np.array([2.2, u, PLATE_TOP + 0.08])
        b = np.array([bx + 0.12, u, beam_v - 0.05])
        d = b - a
        ln = float(np.linalg.norm(d))
        pitch = math.atan2(d[2], d[0])
        mid = (a + b) / 2
        xf = lambda q, mid=mid, pitch=pitch: mid + np.array([q[0] * math.cos(pitch) - q[2] * math.sin(pitch), q[1], q[0] * math.sin(pitch) + q[2] * math.cos(pitch)])
        g.box((0, 0, 0), (ln, 0.07, 0.11), "tk_buffer_iron", xf=xf)
        # buffers: a sleeve and a disc head facing -X
        g.cylinder((bx - 0.17, u, beam_v), (bx - 0.45, u, beam_v), 0.11, "tk_buffer_iron", n=12)
        g.cylinder((bx - 0.45, u, beam_v), (bx - 0.51, u, beam_v), 0.19, "tk_buffer_iron", n=16)
        # rail end caps at the H0's end
        ring = [np.array([4.0, u + du, PLATE_TOP + dv]) for du, dv in RAIL]
        g.poly(ring[::-1], "tk_rail")
    g.box((bx, 0.0, beam_v), (0.34, 2.5, 0.42), "tk_buffer_wood")
    # a timber block across the rails in front of the posts
    g.box((bx + 0.45, 0.0, (SLEEPER_TOP + 0.62) / 2), (0.3, 2.6, 0.62 - SLEEPER_TOP + 0.04), "tk_sleeper", col=(0.95, 0.95, 0.95))
    # the ballast closes with a sloping end beyond the line's end
    rings = [[np.array([4.0, u, v]) for u, v in BALLAST], [np.array([4.12, u, v]) for u, v in BALLAST],
             [np.array([4.8, u * 0.86, -0.06]) for u, v in BALLAST]]
    ids = [[g.vert(q) for q in r] for r in rings]
    for a, b in zip(ids[:-1], ids[1:]):
        for k in range(len(BALLAST) - 1):
            g.face([a[k], b[k], b[k + 1], a[k + 1]], "tk_ballast")
    return g


PARTS = ["core_straight", "core_diag", "h0", "h45_l", "h45_r", "h90_l", "h90_r"]
RAMPS = [("core_straight_up", "core_straight", 2.5), ("core_straight_dn", "core_straight", -2.5), ("h0_up", "h0", 1.25), ("h0_dn", "h0", -1.25),
         ("h45_l_up", "h45_l", 1.25), ("h45_l_dn", "h45_l", -1.25), ("h45_r_up", "h45_r", 1.25), ("h45_r_dn", "h45_r", -1.25)]


def end_of(p):
    x, y, h = p.at(p.L)
    return [round(x, 4), round(y, 4), round(p.z(p.L), 4), round(math.degrees(h), 3)]


def check_faces_out(g):
    """The ballast's top must face up: catches a sweep wound the wrong way."""
    v = np.array(g.v)
    for idx, slot, *_ in g.f:
        if slot == "tk_ballast":
            q = v[list(idx)]
            n = np.cross(q[1] - q[0], q[2] - q[0])
            if q[:, 2].min() > BALLAST_TOP - 0.01:
                assert n[2] > 0, "ballast top faces down: sweep winding is reversed"
                return


def export_all():
    import json
    kit = {"tile_m": T, "level_m": C.LEVEL, "formation": "origin on the formation (ground); rail top at %.3f m" % (PLATE_TOP + RAIL_H), "parts": {}}
    for kind in PARTS:
        g, p = part(kind)
        check_faces_out(g)
        side = C.export_asset(g.to_object("track_" + kind), "track_" + kind, {"length_m": round(p.L, 4), "end": end_of(p), "rise_m": 0.0})
        kit["parts"]["track_" + kind] = {k: side[k] for k in ("length_m", "end", "tris", "slots", "bounds_m")}
    for name, kind, rise in RAMPS:
        g, p = part(kind, rise=rise)
        side = C.export_asset(g.to_object("track_" + name), "track_" + name, {"length_m": round(p.L, 4), "end": end_of(p), "rise_m": rise})
        kit["parts"]["track_" + name] = {k: side[k] for k in ("length_m", "end", "tris", "slots", "bounds_m")}
    g = buffer_stop()
    side = C.export_asset(g.to_object("track_buffer"), "track_buffer", {"place": "same transform as the track_h0 it caps"})
    kit["parts"]["track_buffer"] = {k: side[k] for k in ("tris", "slots", "bounds_m")}
    with open(os.path.join(C.EXPORT, "track_kit.json"), "w", encoding="utf-8") as f:
        json.dump(kit, f, indent=1)
    os.makedirs(C.OUT, exist_ok=True)
    with open(os.path.join(C.OUT, "track_kit.json"), "w", encoding="utf-8") as f:
        json.dump(kit, f, indent=1)


if __name__ == "__main__":
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for a in argv:
        if a.startswith("export="):        # a folder of one's own (C:/ttd/export is read by every checkout's import)
            C.EXPORT = os.path.join(a.split("=", 1)[1], "tiles")
    C.clear_scene()
    if not argv or "export" in argv:
        export_all()
    if "review" in argv:
        import review
        C.clear_scene()
        review.track_loop()
