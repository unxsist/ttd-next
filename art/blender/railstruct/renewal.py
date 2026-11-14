"""Foundations and renewal sites (docs/art/asset-contract.md, "Foundations and renewal sites"; docs/art/eras.md 6.1).

    tools/buildpc/bl.sh railstruct art/blender/railstruct/renewal.py [--only=found,site1900,site1960,shared] [--norender] [--nomask]

FOUNDATIONS hang from their top: z = 0 is the floor of the building (the top of the plinth course), the wall runs down
to z = -2.2 and the ground hides the rest. Wall segments are 1.0 m along X, the outer face at y = 0 looking -Y.
  prop_foundation_<brick|stone|concrete>_a           a 1.0 m segment
  prop_foundation_<brick|stone|concrete>_corner_a    the outer corner where two runs meet (origin on the corner)
  prop_foundation_steps_<brick|stone|concrete>_a     a flight from a landing at z = 0 down toward -Y, 0.17 m a step

RENEWAL SITES, in a 1900 and a 1960 look where the eras differ:
  prop_site_hoarding_<look>_a, _gate_<look>_a, prop_site_scaffold_<look>_a, _top_a, prop_site_frame_<look>_a,
  prop_site_crane_<look>_a (+ its slewing part _jib), prop_site_machine_<look>_a, prop_site_rubble_a, prop_site_cleared_a.
Workers: anchors `worker_*` and a `people` block naming the life artist's `person_labourer_a` (clip `work_shovel`).
"""
import math
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import numpy as np  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from railstruct import rs  # noqa: E402
from railstruct.guideway import tube, sticker, poster  # noqa: E402

BR, RUB, TRIM, CON, TB, TIM, ST, IRN, EARTH = "m_brick", "m_stone_rubble", "m_ashlar_trim", "m_stone_concrete", "m_timber_boards", "m_timber", "m_steel", "m_iron", "m_earth"
DEPTH = 2.2
WHITE = (1.0, 1.0, 1.0)
CONC = (0.80, 0.80, 0.78)
POLE = (0.30, 0.24, 0.17)
BOARD = (0.62, 0.55, 0.45)
GALV = (0.46, 0.47, 0.48)
RUST = (0.20, 0.09, 0.045)
YELLOW = (0.55, 0.40, 0.06)
ENGINE_GREEN = (0.06, 0.09, 0.06)
BLACK = (0.03, 0.03, 0.03)
LOOKS = ("1900", "1960")


# ---------------------------------------------------------------- shared helpers

def face_cells(g, mat, a, b, z0, z1, n, tint, cx=0.25, cz=0.22):
    (ax, ay), (bx, by) = a, b
    nx = max(1, int(round(math.hypot(bx - ax, by - ay) / cx)))
    nz = max(1, int(round((z1 - z0) / cz)))
    for i in range(nx):
        p0 = (ax + (bx - ax) * i / nx, ay + (by - ay) * i / nx)
        p1 = (ax + (bx - ax) * (i + 1) / nx, ay + (by - ay) * (i + 1) / nx)
        for j in range(nz):
            za, zb = z0 + (z1 - z0) * j / nz, z0 + (z1 - z0) * (j + 1) / nz
            g.poly(mat, [(p0[0], p0[1], za), (p1[0], p1[1], za), (p1[0], p1[1], zb), (p0[0], p0[1], zb)], n, tint)


def pole(g, p0, p1, r=0.045, tint=POLE, mat=TIM, seg=6):
    tube(g, mat, p0, p1, r, g.jit(tint, 0.12), seg)


def boards(g, x0, x1, y0, y1, z, n, tint=BOARD, t=0.04, gap=0.012):
    """n scaffold boards side by side across y0..y1, running along X."""
    w = (y1 - y0) / n
    for i in range(n):
        g.box(TB, (x0 + g.rng.uniform(-0.05, 0.05), y0 + i * w + gap / 2, z), (x1 + g.rng.uniform(-0.05, 0.05), y0 + (i + 1) * w - gap / 2, z + t),
              ch=0.004, tint=g.jit(tint, 0.18))


def story(seed=0, damp_top=None, damp=0.0, extra=None):
    """The asset's own history: damp darkening toward the foot (or below a line), splashed mud; extra = (fn) adds more."""
    from lib.sdf import Noise
    base = rs.weather(seed=seed, drift=0.06)
    nz = Noise(seed + 9)

    def fn(P, N, M=None, T=None):
        k = np.asarray(base(P, N, M, T), np.float64)
        if k.ndim == 1:
            k = np.repeat(k[:, None], 3, 1)
        P = np.asarray(P, np.float64)
        n1 = nz.fbm(P.astype(np.float32) * np.array([1.2, 1.2, 1.6], np.float32), 3)
        if damp_top is not None:
            t = np.clip((damp_top - P[:, 2]) / 0.9 + 0.3 * n1, 0.0, 1.0) * damp
            k = k * (1 - t[:, None]) + k * t[:, None] * np.array([0.62, 0.66, 0.58])
        if extra:
            k = extra(P, N, M, k, n1)
        return np.clip(k, 0.0, 12.0)
    return fn


# ---------------------------------------------------------------- foundations

FOUND = {"brick": dict(wall=BR, top=BR, tint=WHITE, era="1850-1949"), "stone": dict(wall=RUB, top=TRIM, tint=WHITE, era="all, rural"),
         "concrete": dict(wall=CON, top=CON, tint=CONC, era="1950 on")}
T_WALL = 0.45


def wall_top(g, mat, x0, x1, kind):
    """The plinth course: a projecting brick band with a chamfer; a dressed stone course; a plain concrete edge."""
    if kind == "brick":
        g.box(BR, (x0, -0.045, -0.15), (x1, T_WALL, 0.0), ch=0.012, tint=g.jit((0.92, 0.88, 0.86), 0.06), grow=False)
        g.box(BR, (x0, -0.025, -0.24), (x1, 0.0, -0.15), ch=0.01, tint=(0.70, 0.66, 0.64), grow=False)              # the blue-brick damp course
    elif kind == "stone":
        n = max(1, int(round((x1 - x0) / 0.5)))
        for i in range(n):
            a, b = x0 + (x1 - x0) * i / n, x0 + (x1 - x0) * (i + 1) / n
            g.box(TRIM, (a + 0.004, -0.05, -0.22), (b - 0.004, T_WALL, 0.0), ch=0.02, tint=g.jit(rs.STONE, 0.10))
    else:
        g.box(CON, (x0, -0.02, -0.10), (x1, T_WALL, 0.0), ch=0.008, tint=g.jit(CONC, 0.04), grow=False)


def build_found(kind, seed):
    g = rs.Geo(seed)
    f = FOUND[kind]
    face_cells(g, f["wall"], (-0.5, 0.0), (0.5, 0.0), -DEPTH, -0.15 if kind != "concrete" else -0.10, (0, -1, 0), f["tint"])
    g.box(f["wall"], (-0.5, 0.002, -DEPTH), (0.5, T_WALL, -0.2), tint=f["tint"], skip=("-y", "-x", "+x"))
    wall_top(g, f["wall"], -0.5, 0.5, kind)
    if kind != "concrete" and g.rng.random() < 1.0:                                     # an air brick / vent just under the course
        g.box("m_iron", (-0.12 + g.rng.uniform(-0.2, 0.2), -0.012, -0.48), (0.10, 0.02, -0.34), tint=RUST)
    return g


def build_corner(kind, seed):
    """The outer corner: the walls run +X and +Y from it, their outer faces -Y and -X. Origin on the corner, top."""
    g = rs.Geo(seed)
    f = FOUND[kind]
    zt = -0.15 if kind != "concrete" else -0.10
    face_cells(g, f["wall"], (0.0, 0.0), (T_WALL, 0.0), -DEPTH, zt, (0, -1, 0), f["tint"])
    face_cells(g, f["wall"], (0.0, T_WALL), (0.0, 0.0), -DEPTH, zt, (-1, 0, 0), f["tint"])
    if kind == "brick":
        g.box(BR, (-0.045, -0.045, -0.15), (T_WALL, T_WALL, 0.0), ch=0.012, tint=(0.92, 0.88, 0.86), grow=False)
        g.box(BR, (-0.025, -0.025, -0.24), (T_WALL, T_WALL, -0.15), ch=0.01, tint=(0.70, 0.66, 0.64), grow=False)
    elif kind == "stone":
        g.box(TRIM, (-0.05, -0.05, -0.22), (T_WALL, T_WALL, 0.0), ch=0.02, tint=g.jit(rs.STONE, 0.08))
        for i in range(6):                                                               # quoins down the corner
            z1 = -0.22 - 0.33 * i
            a, b = (0.42, 0.22) if i % 2 else (0.22, 0.42)
            g.box(TRIM, (-0.03, -0.03, z1 - 0.32), (a, b, z1 - 0.004), ch=0.015, tint=g.jit(rs.STONE, 0.10))
    else:
        g.box(CON, (-0.02, -0.02, -0.10), (T_WALL, T_WALL, 0.0), ch=0.008, tint=CONC, grow=False)
    return g


def build_steps(kind, seed):
    """A landing (y = -0.9 .. 0, top at z = 0) and a flight down toward -Y, 0.17 m a step, 1.2 m wide, between low side
    walls. The building's face is y = 0."""
    g = rs.Geo(seed)
    f = FOUND[kind]
    tread_mat = {"brick": TRIM, "stone": TRIM, "concrete": CON}[kind]
    tt = rs.STONE if kind != "concrete" else CONC
    rise, run, W = 0.17, 0.30, 0.6
    n = int(math.ceil(DEPTH / rise))
    g.box(tread_mat, (-W, -0.9, -0.08), (W, 0.02, 0.0), ch=0.015, tint=g.jit(tt, 0.06))
    g.box(f["wall"], (-W, -0.9, -DEPTH), (W, 0.0, -0.08), tint=f["tint"], skip=("+z", "-z"))
    for i in range(n):
        y1 = -0.9 - run * i
        z1 = -rise * (i + 1)
        g.box(tread_mat, (-W + 0.004, y1 - run - 0.025, z1 - 0.06), (W - 0.004, y1 + 0.006, z1), ch=0.012, tint=g.jit(tt, 0.08))
        g.box(f["wall"], (-W + 0.01, y1 - run, z1 - rise * 2), (W - 0.01, y1, z1 - 0.06), tint=f["tint"], skip=("+z",))
    yend = -0.9 - run * n
    for sx in (-1, 1):                                                                   # the side walls, coped, falling with the flight
        xa, xb = sorted((sx * W, sx * (W + 0.23)))
        pts = [(-0.0, 0.25), (-0.9, 0.25), (yend, -DEPTH + 0.25), (yend, -DEPTH), (0.0, -DEPTH)]
        g.prism(f["wall"], [(y, z) for y, z in pts], xa, xb, axis="x", tint=f["tint"])
        cm = TRIM if kind != "concrete" else CON
        L = math.hypot(yend + 0.9, DEPTH)
        ang = math.atan2(DEPTH, -(yend + 0.9))
        with g.at(M=rs.frame_axes(((xa + xb) / 2, -0.9, 0.25), (1, 0, 0), (0, -math.cos(ang), -math.sin(ang)), (0, -math.sin(ang), math.cos(ang)))):
            g.box(cm, (-(xb - xa) / 2 - 0.03, 0.0, 0.0), ((xb - xa) / 2 + 0.03, L, 0.09), ch=0.012, tint=g.jit(tt, 0.06))
        g.box(cm, (xa - 0.03, -0.9, 0.25), (xb + 0.03, 0.02, 0.34), ch=0.012, tint=g.jit(tt, 0.06))
    if kind != "concrete":                                                               # an iron handrail on one side
        g._iron = True
        xh = W + 0.115
        tube(g, "m_paint", (xh, -0.9, 0.34 + 0.85), (xh, yend * 0.7, -DEPTH * 0.7 + 0.85), 0.02, BLACK, 6)
        for t in (0.0, 0.5, 1.0):
            y, z = -0.9 + (yend * 0.7 + 0.9) * t, 0.34 - (DEPTH * 0.7 + 0.34) * t
            tube(g, "m_paint", (xh, y, z), (xh, y, z + 0.85), 0.015, BLACK, 6)
        g._iron = False
    g.anchor("door", (0.0, 0.0, 0.0))
    return g


def found_shade(seed):
    def wear(P, N, M, k, n1):
        up = N[:, 2] > 0.5
        mid = np.exp(-(P[:, 0] / 0.32) ** 2) * up                                       # treads worn pale in the middle
        return k * (1 - 0.45 * mid[:, None]) + k * 0.45 * mid[:, None] * np.array([1.12, 1.11, 1.08])
    return story(seed, damp_top=-0.25, damp=0.75, extra=wear)


# ---------------------------------------------------------------- hoardings and gates

def build_hoarding(look, seed, gate=False):
    """2.0 m of hoarding (4.0 m for the gate), 2.4 m high, its face at y = 0 toward -Y; posts and rails behind (+Y)."""
    g = rs.Geo(seed)
    L = 4.0 if gate else 2.0
    H = 2.4
    if look == "1900":
        for x in (-L / 2, L / 2):                                                       # stout posts
            g.box(TIM, (x - 0.06, 0.03, -0.3), (x + 0.06, 0.15, H + 0.05), tint=g.jit(POLE, 0.1), grow=False)
        for z in (0.3, 1.25, 2.15):
            g.box(TIM, (-L / 2, 0.025, z), (L / 2, 0.10, z + 0.09), tint=g.jit(POLE, 0.1))
        n = int(L / 0.16)
        for i in range(n):                                                               # rough boards, a ragged top
            xa, xb = -L / 2 + L * i / n, -L / 2 + L * (i + 1) / n
            g.box(TB, (xa + 0.003, 0.0, -0.05), (xb - 0.003, 0.024, H + g.rng.uniform(-0.12, 0.05)), tint=g.jit(BOARD, 0.25), grow=False)
        if gate:
            for sx in (-1, 1):                                                           # two leaves, a brace across each, a bar
                with g.at((sx * L / 4, -0.03, 0.0)):
                    g.prism(TIM, [(-0.85, 0.35), (-0.75, 0.35), (0.85, 2.0), (0.75, 2.0)], -0.04, -0.01, axis="y", tint=g.jit(POLE, 0.1))
            g.box("m_iron", (-0.6, -0.06, 1.15), (0.6, -0.03, 1.21), tint=RUST)
        for _ in range(3 if not gate else 2):                                            # bill posters pasted over each other
            poster(g, g.rng.uniform(-L / 2 + 0.5, L / 2 - 0.5), 0.0, g.rng.uniform(0.7, 1.0), (0, -1, 0), w=g.rng.uniform(0.6, 0.9), h=g.rng.uniform(0.8, 1.1))
    else:
        for x in (-L / 2, L / 2):                                                        # scaffold-tube posts
            tube(g, ST, (x, 0.08, -0.3), (x, 0.08, H + 0.1), 0.024, GALV, 8)
            tube(g, ST, (x, 0.08, H * 0.7), (x, 0.9, -0.05), 0.024, GALV, 8)            # a raking strut
        for z in (0.4, 2.0):
            tube(g, ST, (-L / 2, 0.06, z), (L / 2, 0.06, z), 0.024, GALV, 8)
        n = int(round(L / 1.22)) if L > 2 else 2
        col = g.rng.choice(((0.10, 0.20, 0.12), (0.12, 0.17, 0.26), (0.40, 0.38, 0.33)))
        for i in range(n):                                                               # painted plywood sheets, each faded its own way
            xa, xb = -L / 2 + L * i / n, -L / 2 + L * (i + 1) / n
            face_cells(g, TB, (xa + 0.004, 0.0), (xb - 0.004, 0.0), 0.0, H, (0, -1, 0), g.jit(col, 0.12), cx=0.3, cz=0.3)
            g.box(TB, (xa + 0.004, 0.0, 0.0), (xb - 0.004, 0.018, H), tint=g.jit(col, 0.12), skip=("-y",))
        if gate:
            g.box(ST, (-0.02, -0.03, 0.0), (0.02, 0.0, H), tint=GALV)
            g.box("m_iron", (-0.08, -0.06, 1.0), (0.08, -0.03, 1.12), tint=RUST)
        for _ in range(2):
            poster(g, g.rng.uniform(-L / 2 + 0.6, L / 2 - 0.6), -0.001, g.rng.uniform(0.9, 1.2), (0, -1, 0), w=0.62, h=0.88, torn=g.rng.random() < 0.5)
        for _ in range(6):
            sticker(g, (g.rng.uniform(-L / 2 + 0.1, L / 2 - 0.1), 0.0, g.rng.uniform(0.6, 1.8)), (0, -1, 0), size=(g.rng.uniform(0.05, 0.14), g.rng.uniform(0.04, 0.1)))
    return g


# ---------------------------------------------------------------- scaffolding

def build_scaffold(look, seed, top=False):
    """One bay: 2.0 m along X (standards at x = -1 and +1, so neighbours share them exactly), 1.2 m out from the
    facade (y = 0 .. -1.2), one lift 2.0 m high with its boards at the top. top: the guard rail and toe boards that end
    the stack, origin on the boards (z = 0)."""
    g = rs.Geo(seed)
    if look == "1900":
        pr, ptint, mat = 0.065, POLE, TIM
    else:
        pr, ptint, mat = 0.024, GALV, ST
    rows = (-1.12,) if look == "1900" else (-1.12, -0.12)
    if not top:
        for x in (-1.0, 1.0):
            for y in rows:
                tube(g, mat, (x, y, 0.0), (x, y, 2.0), pr, ptint, 6 if look == "1900" else 8)
        for y in rows:
            tube(g, mat, (-1.02, y, 1.95), (1.02, y, 1.95), pr * 0.85, g.jit(ptint, 0.1), 6)               # ledgers
        for x in (-0.6, 0.0, 0.6):
            tube(g, mat, (x, -1.20, 1.88), (x, 0.10 if look == "1900" else -0.05, 1.88), pr * 0.7, g.jit(ptint, 0.1), 6)   # putlogs / transoms, into the wall for 1900
        boards(g, -1.0, 1.0, -1.1, -0.08, 1.98, 5 if look == "1960" else 4)
        if look == "1900":                                                               # lashings: dark bands round the joints
            for x in (-1.0, 1.0):
                g.lathe(TIM, [(pr + 0.012, -0.06), (pr + 0.012, 0.06)], 6, center=(x, -1.12, 1.95), tint=(0.12, 0.10, 0.07))
            tube(g, mat, (-1.0, -1.12, 0.05), (1.0, -1.12, 1.9), pr * 0.7, g.jit(ptint, 0.1), 6)            # a brace
        else:
            tube(g, mat, (-1.0, -1.12, 0.1), (1.0, -1.12, 1.9), pr, GALV, 8)
            for x in (-1.0, 1.0):
                for y in rows:
                    g.box(ST, (x - 0.07, y - 0.07, -0.01), (x + 0.07, y + 0.07, 0.008), tint=GALV)                 # base plates
                    g.box(TB, (x - 0.2, y - 0.11, -0.04), (x + 0.2, y + 0.11, -0.01), tint=g.jit(BOARD, 0.2))
    else:
        for x in (-1.0, 1.0):
            for y in rows:
                tube(g, mat, (x, y, 0.0), (x, y, 1.15), pr, ptint, 6 if look == "1900" else 8)
        for z in (0.5, 1.0):
            tube(g, mat, (-1.02, -1.12, z), (1.02, -1.12, z), pr * 0.85, g.jit(ptint, 0.1), 6)
        g.box(TB, (-1.0, -1.17, 0.04), (1.0, -1.13, 0.19), tint=g.jit(BOARD, 0.2))      # toe board
        if look == "1960":
            g.box("m_cloth", (-1.0, -1.20, 0.0), (1.0, -1.19, 1.1), tint=(0.08, 0.20, 0.16))   # a strip of debris netting
    return g


# ---------------------------------------------------------------- frames

def build_frame(look, seed):
    """One 4 x 4 m bay of a frame one storey (3.2 m) high, origin at its centre on its floor. Corner columns are shared
    exactly with the neighbouring bays."""
    g = rs.Geo(seed)
    if look == "1900":
        for x in (-2.0, 2.0):                                                            # brick piers (fixed tint: neighbours coincide)
            for y in (-2.0, 2.0):
                g.box(BR, (x - 0.23, y - 0.23, 0.0), (x + 0.23, y + 0.23, 3.0), tint=WHITE, grow=False)
        for y in (-2.0, 2.0):                                                            # a timber wall plate on the piers
            g.box(TIM, (-2.2, y - 0.12, 3.0), (2.2, y + 0.12, 3.08), tint=(0.42, 0.34, 0.24), grow=False)
        for i in range(11):                                                              # joists, pale new timber, and boards half laid
            x = -2.0 + 0.4 * i
            g.box(TIM, (x - 0.035, -2.15, 3.08), (x + 0.035, 2.15, 3.30), tint=g.jit((0.62, 0.50, 0.34), 0.08), grow=False)
        nb = 9
        for i in range(nb):
            x0 = -2.0 + 0.45 * i
            if i < 6:
                g.box(TB, (x0 + 0.003, -2.0, 3.30), (x0 + 0.447, 2.0, 3.33), tint=g.jit((0.70, 0.60, 0.46), 0.1))
        g.anchor("worker_a", (1.4, 0.4, 3.30))
    else:
        for x in (-2.0, 2.0):
            for y in (-2.0, 2.0):
                g.box(CON, (x - 0.18, y - 0.18, 0.0), (x + 0.18, y + 0.18, 3.0), tint=CONC, grow=False)
                for dx in (-0.1, 0.1):                                                   # starter bars for the next storey
                    for dy in (-0.1, 0.1):
                        tube(g, IRN, (x + dx, y + dy, 3.2), (x + dx, y + dy, 3.95), 0.008, RUST, 4)
        g.box(CON, (-2.2, -2.2, 3.0), (2.2, 2.2, 3.2), tint=g.jit(CONC, 0.03), grow=False)
        for x in (-1.0, 0.0, 1.0):                                                       # props still under the slab
            for y in (-1.0, 1.0):
                tube(g, ST, (x, y, 0.0), (x, y, 2.98), 0.025, g.jit((0.30, 0.18, 0.07), 0.2), 6)
        g.box(TB, (-1.4, -1.4, 2.88), (1.4, 1.4, 2.98), tint=g.jit((0.55, 0.38, 0.20), 0.1))   # the formwork deck left in
        for k in range(6):                                                               # a bundle of bars on the slab
            tube(g, IRN, (-1.6, 0.9 + 0.03 * k, 3.25), (1.2, 0.95 + 0.03 * k, 3.25), 0.008, RUST, 4)
        g.anchor("worker_a", (0.6, -0.8, 3.2))
    return g


# ---------------------------------------------------------------- rubble and cleared ground

def heap(g, cx, cy, rx, ry, h, mat, tint, n=24):
    xs = np.linspace(-1, 1, n + 1)
    V, F = [], []
    for j, v in enumerate(xs):
        for i, u in enumerate(xs):
            r = math.sqrt(u * u + v * v)
            z = h * max(0.0, 1 - r ** 1.6) + 0.08 * g.rng.uniform(-1, 1) * (r < 0.95) - 0.12
            V.append((cx + u * rx, cy + v * ry, z))
    for j in range(n):
        for i in range(n):
            F.append((j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i))
    g.add(mat, V, F, tint, smooth=True)


def build_rubble(seed=5):
    """A heap of broken brick, stone and timber about 6 x 6 x 2 m, origin at its centre on the ground."""
    g = rs.Geo(seed)
    heap(g, 0.0, 0.0, 3.0, 3.0, 1.9, RUB, (0.78, 0.66, 0.58))
    heap(g, 0.9, -0.6, 1.6, 1.4, 2.2, BR, (0.85, 0.80, 0.78), n=16)
    from railstruct.weir import rough
    for _ in range(220):                                                                 # broken bricks and lumps
        a, r = g.rng.uniform(0, 2 * math.pi), 2.9 * math.sqrt(g.rng.random())
        x, y = r * math.cos(a), r * math.sin(a)
        z = max(0.0, 1.9 * (1 - (r / 3.0) ** 1.6)) - 0.05
        sz = g.rng.uniform(0.08, 0.32)
        mat = BR if g.rng.random() < 0.6 else RUB
        rough(g, mat, (x, y, z + sz * 0.15), (sz * 1.8, sz * 1.1, sz * 0.7), g.jit((0.85, 0.80, 0.78), 0.2), d=0.35)
    for _ in range(9):                                                                   # joists and floorboards sticking out
        a = g.rng.uniform(0, 2 * math.pi)
        p0 = np.array((math.cos(a) * 0.6, math.sin(a) * 0.6, 1.2))
        p1 = p0 + np.array((math.cos(a + 0.4) * 2.6, math.sin(a + 0.4) * 2.6, g.rng.uniform(-1.2, 0.6)))
        tube(g, TIM, tuple(p0), tuple(p1), g.rng.uniform(0.04, 0.08), g.jit((0.32, 0.26, 0.19), 0.2), 4)
    g.box(TB, (-2.4, 1.2, 0.3), (-1.6, 1.25, 2.1), tint=(0.12, 0.17, 0.12))             # a door lying on it
    tube(g, IRN, (1.2, 2.0, 0.4), (2.6, 1.0, 1.4), 0.03, RUST, 6)                       # a bent pipe
    g.anchor("dust_a", (0.0, 0.0, 2.0))
    g.anchor("dust_b", (1.6, -1.2, 1.0))
    g.anchor("worker_a", (-2.7, -2.4, 0.0))
    return g


def build_cleared(seed=6):
    """One 8 x 8 m tile of cleared site: trodden mud with tyre tracks, puddles, a pallet of bricks, timber, pipes, a sand
    pile. Origin at the tile's centre on the ground; the ground surface lies 2 cm above it."""
    g = rs.Geo(seed)
    n = 32
    V = [(-4 + 8 * i / n, -4 + 8 * j / n, 0.02 + 0.03 * math.sin(1.7 * i / 3) * math.sin(1.1 * j / 3)) for j in range(n + 1) for i in range(n + 1)]
    F = [(j * (n + 1) + i, j * (n + 1) + i + 1, (j + 1) * (n + 1) + i + 1, (j + 1) * (n + 1) + i) for j in range(n) for i in range(n)]
    g.add(EARTH, V, F, (0.62, 0.58, 0.54), smooth=True)
    for (cx, cy, rx, ry) in ((-1.5, -2.2, 0.9, 0.5), (1.8, 1.0, 1.3, 0.7), (-2.6, 2.4, 0.5, 0.35), (0.4, -0.2, 0.6, 0.4)):   # puddles
        ring = [(cx + rx * math.cos(q) * (1 + 0.15 * math.sin(3 * q)), cy + ry * math.sin(q) * (1 + 0.12 * math.cos(2 * q)), 0.055) for q in np.linspace(0, 2 * math.pi, 15)[:-1]]
        g.poly("glass_water", ring, (0, 0, 1))
    for k in range(10):                                                                  # a pallet of bricks
        for j in range(5):
            g.box(BR, (2.0 + 0.23 * (k % 5), -3.0 + 0.11 * j, 0.15 + 0.08 * (k // 5)), (2.22 + 0.23 * (k % 5), -2.9 + 0.11 * j, 0.22 + 0.08 * (k // 5)), tint=g.jit(WHITE, 0.1))
    g.box(TB, (1.95, -3.05, 0.02), (3.2, -2.4, 0.15), tint=g.jit(BOARD, 0.1))
    for k in range(7):                                                                   # a stack of timber
        g.box(TIM, (-3.4, 0.4 + 0.11 * (k % 4), 0.04 + 0.1 * (k // 4)), (-1.0, 0.5 + 0.11 * (k % 4), 0.13 + 0.1 * (k // 4)), tint=g.jit((0.45, 0.36, 0.25), 0.15))
    for k in range(3):                                                                   # drain pipes
        g.lathe(CON, [(0.22, 0.0), (0.22, 1.2), (0.17, 1.2), (0.17, 0.0), (0.22, 0.0)], 12, center=(0.3 + 0.48 * k, 3.0, 0.24), tint=g.jit(CONC, 0.08), axis="x")
    heap(g, -2.4, -2.6, 1.0, 0.9, 0.6, EARTH, (1.1, 0.95, 0.7), n=10)                    # a sand pile
    for (y0, y1) in ((-3.95, 3.95),):                                                    # tyre ruts as darker strips
        for x in (-0.6, 0.6):
            g.poly(EARTH, [(x - 0.18, y0, 0.03), (x + 0.18, y0, 0.03), (x + 0.18, y1, 0.03), (x - 0.18, y1, 0.03)], (0, 0, 1), (0.45, 0.42, 0.38))
    g.anchor("worker_a", (-1.8, 0.0, 0.02))
    g.anchor("worker_b", (2.4, -1.8, 0.02))
    return g


# ---------------------------------------------------------------- cranes

def lattice(g, p0, p1, w, bays, r=0.03, tint=YELLOW, square=True):
    """A lattice mast or jib from p0 to p1: chords at the corners of a w x w square (or a triangle), diagonals."""
    p0, p1 = np.asarray(p0, float), np.asarray(p1, float)
    d = (p1 - p0) / np.linalg.norm(p1 - p0)
    a = np.cross(d, (0, 0, 1.0)) if abs(d[2]) < 0.9 else np.array((1.0, 0, 0))
    a /= np.linalg.norm(a)
    b = np.cross(d, a)
    corners = [(-1, -1), (1, -1), (1, 1), (-1, 1)] if square else [(-1, -1), (1, -1), (0, 1)]
    off = [a * u * w / 2 + b * v * w / 2 for u, v in corners]
    for o in off:
        tube(g, "m_paint", p0 + o, p1 + o, r, tint, 6)
    for k in range(bays):
        q0, q1 = p0 + (p1 - p0) * k / bays, p0 + (p1 - p0) * (k + 1) / bays
        for i in range(len(off)):
            o0, o1 = off[i], off[(i + 1) % len(off)]
            tube(g, "m_paint", q0 + o0, q1 + o1, r * 0.6, tint, 4)
            tube(g, "m_paint", q1 + o0, q1 + o1, r * 0.6, tint, 4)


def build_crane_1960(seed=7):
    """A tower crane about 35 m: base ballast, a lattice mast, the slewing unit and cab (part of the rotor), the jib
    (40 m) and counter-jib with its blocks. Returns (fixed, rotor): the rotor's origin is on the slewing ring (z = MAST)."""
    MAST = 30.0
    g = rs.Geo(seed)
    g._iron = True
    for x in (-2.2, 2.2):                                                                # cross base and ballast blocks
        g.box(CON, (x - 0.5, -2.6, 0.0), (x + 0.5, 2.6, 0.8), ch=0.02, tint=g.jit(CONC, 0.06))
    g.box(CON, (-2.0, -0.9, 0.8), (2.0, 0.9, 1.4), ch=0.02, tint=g.jit(CONC, 0.06))
    lattice(g, (0, 0, 1.4), (0, 0, MAST), 1.6, 14, r=0.045)
    g.box("m_paint", (-0.95, -0.95, MAST - 0.2), (0.95, 0.95, MAST), tint=YELLOW)
    g._iron = False
    r = rs.Geo(seed + 1)
    r._iron = True
    r.box("m_paint", (-1.0, -1.0, 0.0), (1.0, 1.0, 0.5), tint=YELLOW)                   # slewing ring and turntable
    lattice(r, (0, 0, 0.5), (0, 0, 6.0), 1.2, 3, r=0.04)                                # the tower head
    lattice(r, (0, 0.6, 1.2), (0, 40.0, 1.2), 1.1, 20, r=0.035, square=False)          # the jib, toward +Y
    lattice(r, (0, -0.6, 1.2), (0, -11.0, 1.2), 1.4, 5, r=0.035)                        # counter-jib
    for k in range(4):                                                                   # its concrete blocks
        r.box(CON, (-0.75, -9.0 - 0.45 * k, -0.6), (0.75, -8.6 - 0.45 * k, 1.0), ch=0.02, tint=g.jit(CONC, 0.08))
    tube(r, ST, (0, 0, 6.0), (0, 30.0, 1.75), 0.018, (0.12, 0.12, 0.12), 4)              # pendant ties
    tube(r, ST, (0, 0, 6.0), (0, -10.5, 1.9), 0.018, (0.12, 0.12, 0.12), 4)
    r.box("m_paint", (0.65, 0.3, -0.2), (2.0, 1.9, 2.1), ch=0.03, tint=g.jit(YELLOW, 0.1))   # the cab
    r.poly("glass_clear", [(2.01, 0.4, 0.9), (2.01, 1.8, 0.9), (2.01, 1.8, 1.9), (2.01, 0.4, 1.9)], (1, 0, 0))
    YT = 24.0                                                                             # the trolley, the hook block
    r.box("m_paint", (-0.5, YT - 0.5, 0.15), (0.5, YT + 0.5, 0.55), tint=(0.25, 0.25, 0.25))
    for dx in (-0.08, 0.08):
        tube(r, ST, (dx, YT, 0.15), (dx, YT, -18.0), 0.008, (0.1, 0.1, 0.1), 3)
    r.box("m_paint", (-0.25, YT - 0.25, -18.6), (0.25, YT + 0.25, -18.0), tint=YELLOW)
    r.box("m_paint", (-0.6, YT - 0.6, -19.6), (0.6, YT + 0.6, -18.9), tint=(0.10, 0.10, 0.10))   # a skip of bricks on the hook
    r._iron = False
    r.anchor("hook", (0.0, YT, -18.6))
    r.anchor("exhaust", (1.3, 1.0, 2.2))
    return g, r, MAST


def build_crane_1900(seed=8):
    """A Scotch derrick about 15 m: two stiff timber legs and their sills, a steam winch on the sills (its chimney is the
    `exhaust`), and the slewing mast with its boom (the rotor, origin on the mast's foot bearing)."""
    g = rs.Geo(seed)
    T = (0.34, 0.27, 0.19)
    for a in (math.radians(45), math.radians(135)):                                      # sills and stiff legs
        end = (math.cos(a) * 9.0, math.sin(a) * 9.0)
        g.box(TIM, (-0.2, -0.2, 0.0), (0.2, 0.2, 0.4), tint=T)
        with g.at((0, 0, 0), rot_z=math.degrees(a)):
            g.box(TIM, (0.0, -0.18, 0.0), (9.0, 0.18, 0.36), tint=g.jit(T, 0.1))
        pole(g, (end[0], end[1], 0.36), (0.0, 0.0, 13.2), 0.16, T)
        g.box(CON, (end[0] - 0.8, end[1] - 0.8, 0.36), (end[0] + 0.8, end[1] + 0.8, 1.1), ch=0.03, tint=g.jit((0.55, 0.52, 0.48), 0.1))   # kentledge
    g._iron = True                                                                       # the steam winch: a vertical boiler, a drum
    with g.at((3.4, 0.0, 0.0)):
        g.box("m_paint", (-1.0, -0.8, 0.0), (1.4, 0.8, 0.25), tint=BLACK)
        g.lathe("m_paint", [(0.0, 0.25), (0.45, 0.25), (0.45, 2.1), (0.30, 2.25), (0.0, 2.25)], 12, center=(0.6, 0.0, 0.0), tint=g.jit(ENGINE_GREEN, 0.1))
        tube(g, "m_paint", (0.6, 0.0, 2.2), (0.6, 0.0, 3.6), 0.11, BLACK, 8)
        g.lathe("m_paint", [(0.35, -0.6), (0.35, 0.6)], 12, center=(-0.5, 0.0, 0.75), tint=BLACK, axis="y")
    g._iron = False
    g.anchor("exhaust", (4.0, 0.0, 3.6))
    r = rs.Geo(seed + 1)
    pole(r, (0, 0, 0.4), (0, 0, 14.0), 0.18, T)                                          # the mast
    pole(r, (0, -0.25, 0.9), (0, -12.5, 9.5), 0.15, T)                                   # the boom, raised, toward -Y
    tube(r, ST, (0, 0, 14.0), (0, -12.5, 9.6), 0.012, (0.1, 0.1, 0.1), 4)               # its fall
    tube(r, ST, (0, -12.5, 9.5), (0, -12.5, 3.0), 0.012, (0.1, 0.1, 0.1), 4)
    r.box(IRN, (-0.18, -12.68, 2.6), (0.18, -12.32, 3.0), tint=RUST)
    r.box(TIM, (-0.7, -13.2, 1.7), (0.7, -11.8, 2.5), tint=g.jit(BOARD, 0.1))           # a box of stone on the hook
    r.anchor("hook", (0.0, -12.5, 2.9))
    return g, r, 0.0


# ---------------------------------------------------------------- machines

def tracks(g, x, L, w=0.55, h=0.8):
    g.box("m_iron", (x - w / 2, -L / 2, 0.0), (x + w / 2, L / 2, h), ch=0.12, tint=(0.06, 0.055, 0.05))
    for i in range(int(L / 0.2)):
        y = -L / 2 + 0.1 + 0.2 * i
        g.box("m_iron", (x - w / 2 - 0.01, y - 0.06, -0.01), (x + w / 2 + 0.01, y + 0.06, 0.05), tint=(0.10, 0.07, 0.05))


def build_machine_1960(seed=9):
    """A 1960s tracked excavator, digging toward -Y: crawlers, the house, a boom, a dipper arm and a bucket."""
    g = rs.Geo(seed)
    g._iron = True
    Y = (0.62, 0.42, 0.06)
    for x in (-1.15, 1.15):
        tracks(g, x, 3.8)
    g.box("m_paint", (-1.4, -1.3, 0.8), (1.4, 1.7, 2.1), ch=0.06, tint=g.jit(Y, 0.08))
    g.box("m_paint", (-1.4, 1.2, 0.8), (1.4, 1.9, 1.6), ch=0.05, tint=(0.08, 0.08, 0.08))       # counterweight
    g.box("m_paint", (-1.4, -1.3, 2.1), (-0.2, -0.1, 3.1), ch=0.05, tint=g.jit(Y, 0.08))        # the cab
    g.poly("glass_clear", [(-1.38, -1.31, 2.3), (-0.22, -1.31, 2.3), (-0.22, -1.31, 3.0), (-1.38, -1.31, 3.0)], (0, -1, 0))
    tube(g, "m_paint", (0.4, 1.4, 2.1), (0.4, 1.4, 2.9), 0.06, BLACK, 6)                # exhaust stack
    g.prism("m_paint", [(-1.0, 1.6), (0.2, 1.6), (-3.6, 4.6), (-3.9, 4.2)], 0.15, 0.55, axis="x", tint=g.jit(Y, 0.08))    # the boom
    g.prism("m_paint", [(-3.6, 4.6), (-3.9, 4.2), (-5.0, 1.0), (-4.7, 0.9)], 0.18, 0.52, axis="x", tint=g.jit(Y, 0.08))   # the arm
    g.prism("m_paint", [(-4.7, 0.3), (-5.6, 0.25), (-5.7, 0.9), (-5.0, 1.1)], 0.0, 0.7, axis="x", tint=(0.10, 0.09, 0.08))  # bucket
    tube(g, ST, (0.35, -0.6, 1.8), (0.35, -3.0, 3.6), 0.05, (0.6, 0.6, 0.6), 6)         # a ram
    g._iron = False
    heap(g, 0.35, -5.6, 1.3, 1.1, 0.5, EARTH, (0.9, 0.8, 0.65), n=10)                   # what it is digging
    g.anchor("exhaust", (0.4, 1.4, 2.9))
    g.anchor("dust_a", (0.3, -5.4, 0.4))
    return g


def build_machine_1900(seed=10):
    """A steam navvy of about 1900 on rail wheels: a timber-framed deck, a vertical boiler at the back, the jib, the
    dipper handle and its bucket toward -Y."""
    g = rs.Geo(seed)
    T = (0.34, 0.27, 0.19)
    for x in (-1.0, 1.0):
        g.box(TIM, (x - 0.06, -3.5, 0.0), (x + 0.06, 3.5, 0.12), tint=T)                # temporary rails on sleepers
    for k in range(10):
        g.box(TIM, (-1.4, -3.4 + 0.75 * k, -0.08), (1.4, -3.2 + 0.75 * k, 0.0), tint=g.jit((0.25, 0.20, 0.15), 0.1))
    g._iron = True
    for x in (-1.0, 1.0):
        for y in (-1.5, 1.5):
            g.lathe("m_paint", [(0.0, -0.06), (0.42, -0.06), (0.42, 0.06), (0.0, 0.06)], 12, center=(x, y, 0.54), tint=BLACK, axis="x")
    g.box(TIM, (-1.3, -2.6, 0.95), (1.3, 2.4, 1.35), tint=g.jit(T, 0.1))
    g.box("m_paint", (-1.2, -0.6, 1.35), (1.2, 2.3, 3.6), ch=0.04, tint=g.jit(ENGINE_GREEN, 0.12))      # the engine house
    g.box("m_paint", (-1.35, -0.75, 3.6), (1.35, 2.45, 3.75), tint=BLACK)
    g.lathe("m_paint", [(0.0, 1.35), (0.55, 1.35), (0.55, 3.3), (0.4, 3.5), (0.0, 3.5)], 12, center=(0.0, 2.9, 0.0), tint=BLACK)   # the boiler
    tube(g, "m_paint", (0.0, 2.9, 3.5), (0.0, 2.9, 5.6), 0.16, BLACK, 8)
    g.prism("m_paint", [(-1.0, 1.4), (-0.6, 1.4), (-4.8, 7.2), (-5.1, 6.8)], -0.25, 0.25, axis="x", tint=BLACK)          # the jib
    tube(g, TIM, (0.0, -2.6, 3.2), (0.0, -5.4, 0.9), 0.14, T, 6)                        # the dipper handle
    g.prism("m_paint", [(-5.0, 1.3), (-5.8, 1.0), (-6.0, 0.3), (-5.2, 0.2)], -0.5, 0.5, axis="x", tint=(0.12, 0.10, 0.08))  # the dipper
    tube(g, ST, (0.0, -4.95, 7.0), (0.0, -5.5, 1.2), 0.015, (0.1, 0.1, 0.1), 4)
    g._iron = False
    heap(g, 0.0, -6.3, 1.4, 1.0, 0.7, EARTH, (0.9, 0.8, 0.65), n=10)
    g.anchor("exhaust", (0.0, 2.9, 5.6))
    g.anchor("worker_a", (1.8, 1.0, 0.0))
    return g


# ---------------------------------------------------------------- export

PEOPLE = dict(id="person_labourer_a", clip="work_shovel", note="the life artist's animated worker; stand one at every worker_* anchor, facing a random way")


def _one(g, aid, notes, shade=None, wgz=0.0, extra=None, parts=None, part_kind=None, budget=8000):
    rs.quick_report(g, aid, ignore=("ground_contact", "attachments", "not_too_perfect", "floating", "triangle_budget", "coplanar_faces"))
    ob = rs.finish(g, aid, shade=shade or story(len(aid)))
    tris = shapes.tri_count(ob)
    print(aid, "tris", tris, "(budget", budget, ")")
    ex = dict(extra or {})
    if any(k.startswith("worker") for k in g.anchors):
        ex["people"] = PEOPLE
    ex.setdefault("age", 0.55)
    if "noexport" not in rs.ARGS:
        rs.export_asset(ob, aid, anchors=g.anchors, footprint=None, notes=notes, ground=False, extra=ex, category="prop", wmask_ground_z=wgz, strict=False,
                        parts=parts, part_kind=part_kind)
    return ob


VC = " Vertex colour RGB is tint and must multiply base colour; alpha is sway on foliage only. No text on anything: posters are colour blocks and bars."


def main():
    only = rs.ARGS.get("only", "found,site1900,site1960,shared").split(",")
    if "found" in only:
        for i, kind in enumerate(("brick", "stone", "concrete")):
            era = FOUND[kind]["era"]
            lib.reset()
            _one(build_found(kind, 20 + i), f"prop_foundation_{kind}_a", f"Foundation wall, {kind} ({era}): 1.0 m along X, 0.45 m thick, HANGS FROM ITS TOP: z = 0 is the "
                 "building's floor (the top of the plinth course), the wall runs down to z = -2.2; lay the top at the floor and let the ground hide the rest. Origin: "
                 "the top's middle on the outer face; the face looks -Y; lay segments every 1.0 m along X." + VC, shade=found_shade(20 + i), wgz=None, budget=2000)
            lib.reset()
            _one(build_corner(kind, 30 + i), f"prop_foundation_{kind}_corner_a", f"Foundation corner, {kind}: the outer corner where two runs meet. Origin ON THE CORNER at "
                 "the top (z = 0 = the floor); the walls run from it along +X and +Y, outer faces -Y and -X, 0.45 m thick, down to z = -2.2. Turn it a quarter for the "
                 "other three corners." + VC, shade=found_shade(30 + i), wgz=None, budget=2000)
            lib.reset()
            _one(build_steps(kind, 40 + i), f"prop_foundation_steps_{kind}_a", f"Steps up to a door, {kind}: a landing (y = -0.9 .. 0, top z = 0 at the door's sill) and "
                 "a flight 1.2 m wide going down toward -Y at 0.17 m a step (0.30 m going) to z = -2.2, between coped side walls; the ground hides the steps below it. "
                 "Origin: the middle of the landing's back edge (the building's face) at z = 0; anchor door." + VC, shade=found_shade(40 + i), wgz=None, budget=2000)
    for look in LOOKS:
        if ("site" + look) not in only:
            continue
        lib.reset()
        _one(build_hoarding(look, 50), f"prop_site_hoarding_{look}_a", f"Site hoarding, {look} look: 2.0 m along X, 2.4 m high, its face at y = 0 toward -Y "
             "(outward), posts and rails behind it. Origin on the ground at the face's middle." + VC)
        lib.reset()
        _one(build_hoarding(look, 51, gate=True), f"prop_site_hoarding_gate_{look}_a", f"The gate in the hoarding, {look} look: 4.0 m along X, same frame as the "
             "hoarding." + VC)
        lib.reset()
        _one(build_scaffold(look, 52), f"prop_site_scaffold_{look}_a", f"One scaffold bay, {look} look: 2.0 m along X (standards at x = +/-1.0, shared exactly with "
             "the next bay), 1.2 m out from the facade (y = 0 is the facade, the scaffold on -Y), one lift 2.0 m high with its boards at z = 1.98. Origin on the "
             "facade line at the foot; stack lifts every 2.0 m." + VC)
        lib.reset()
        _one(build_scaffold(look, 53, top=True), f"prop_site_scaffold_{look}_top_a", f"The top of a scaffold stack, {look} look: guard rails and toe board. "
             "Origin on the top lift's boards (place it at the last lift's top, z = 2.0 n)." + VC)
        lib.reset()
        _one(build_frame(look, 54), f"prop_site_frame_{look}_a", f"One bay of a frame going up, {look} look: 4 x 4 m, one storey (3.2 m). Origin at the bay's centre "
             "on its floor; corner " + ("brick piers" if look == "1900" else "columns") + " stand on the corners and coincide exactly with the next bay's; stack "
             "storeys every 3.2 m." + VC)
        lib.reset()
        fx, ro, zr = build_crane_1960() if look == "1960" else build_crane_1900()
        ob_r = _one(ro, f"prop_site_crane_{look}_a_jib", f"The slewing part of prop_site_crane_{look}_a (kind rotor, axis [0, 0, 1]): its origin is the pivot."
                    + VC, part_kind="rotor", wgz=None)
        anchors = {k: [v[0], v[1], v[2] + zr] for k, v in ro.anchors.items()}
        fx.anchors.update(anchors)
        _one(fx, f"prop_site_crane_{look}_a", ("A tower crane about 35 m: the base, the mast; the jib, counter-jib, cab and hook are the rotor part. " if look == "1960" else
             "A Scotch derrick about 15 m: stiff legs and sills, a steam winch; the mast and boom are the rotor part. ") + "Origin on the ground at the slewing axis. "
             "Anchors hook (in the rotor's default pose) and exhaust." + VC, parts=[dict(mesh=f"prop_site_crane_{look}_a_jib", kind="rotor", at=[0.0, 0.0, zr], axis=[0, 0, 1])],
             budget=8000)
        lib.reset()
        if look == "1960":
            _one(build_machine_1960(), "prop_site_machine_1960_a", "A 1960s tracked excavator digging toward -Y, origin on the ground under the slewing centre." + VC)
        else:
            _one(build_machine_1900(), "prop_site_machine_1900_a", "A steam navvy of about 1900 on its temporary rails, digging toward -Y; origin on the ground at "
                 "its middle." + VC)
    if "shared" in only:
        lib.reset()
        _one(build_rubble(), "prop_site_rubble_a", "A demolition heap about 6 x 6 x 2 m: broken brick and stone, joists, a door, a pipe. Origin at its centre on the ground; "
             "scale it with the footprint. Anchors dust_a, dust_b." + VC)
        lib.reset()
        _one(build_cleared(), "prop_site_cleared_a", "A cleared site, one 8 x 8 m tile: trodden mud with ruts and puddles, a pallet of bricks, timber, pipes, sand. Origin at "
             "the tile's centre on the ground; its surface lies 2 cm above it (a flat module like a road's)." + VC)


if __name__ == "__main__":
    main()
