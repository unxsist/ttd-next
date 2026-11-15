"""Ship kit: the hull loft, deck fittings, materials and the export every vessel in art/blender/ships/ shares.

    import sk                      (art/blender/ships on sys.path; the builders do it)
    H = sk.Hull(L=21.0, sheer=[...], keel=[...], bw=[...], bd=[...], full=[...])
    hull = H.build(slots=...)

Conventions (docs/art/asset-contract.md, "Ships"): metres, Z up, nose at -Y, origin at the middle of the hull's length on the
centre line, z = 0 at the LOADED waterline. Left = -X (starboard, green light), right = +X (port, red light): the contract's
axis words, plus the sea's own.

How a hull is made: one lofted skin. At every station along the ship a half section is computed from a few profiles given
as control points along Y (sheer = deck edge height, keel, half-breadth at the waterline and at the deck edge, and a
"fullness" exponent): a superellipse from the keel to the waterline (n = 2 round bilge, n = 6..10 a barge's hard bilge, n < 2
a V), then the topsides flaring out to the deck edge, then the cambered deck to the centre line. Steel hulls get their plating
INTO the skin: strakes "in and out" (every other strake stands a plate thickness proud, so each seam is a ledge that throws a
hair of shadow and catches dirt) and the hungry-horse dish between frames (the plate sinks a centimetre or two between the
ribs; in raking light a real steel hull shows every frame). Timber hulls get planks the same way, narrower.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.join(HERE, "..")
for p in (ART, os.path.join(ART, "rolling"), HERE):
    if p not in sys.path:
        sys.path.append(p)

import bmesh  # noqa: E402
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
import rs  # noqa: E402  (rolling's modelling helpers: plate, revolve, tube, bar, box, studs, finish)
import standards as S  # noqa: E402

CATEGORY = "ship"
LOCAL = "--local" in sys.argv


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for x in argv:
        if x.startswith("--"):
            k, _, v = x[2:].partition("=")
            a[k] = v if v else True
    return a


ARGS = args()
_s = S._srgb

# ------------------------------------------------------------------ slots (class by name: art/blender/weather/recipe.json)
# m_hull_*  painted steel hull plating: rust runs, fender scuffs, salt film (class hull_paint)
# m_ship_*  painted steel superstructure, funnels, masts, deck machinery (class ship_paint)
# m_box_*   shipping containers (class ship_paint)
# m_paint_* painted TIMBER (narrowboat cabins): peels to grey wood (class paint_timber)
# m_timber_* bare, tarred and deck timber (class timber); nosnow_hull_under: below the waterline, not weathered
MATS = {
    "m_hull_paint": (_s(208, 206, 200), 0.48, 0.0),   # near white: the engine tints it per company (sidecar paint_slot)
    "m_hull_paint2": (_s(226, 222, 212), 0.45, 0.0),  # near white: the company's SECONDARY colour (sidecar paint_slot2): bands, sheer line, funnel band
    "m_hull_boot": (_s(28, 27, 27), 0.55, 0.0),       # boot-topping band at the waterline
    "m_hull_black": (_s(26, 26, 27), 0.50, 0.0),      # topsides that are always black (riveted lighters, the packet)
    "nosnow_hull_under": (_s(128, 42, 32), 0.70, 0.0), # red antifouling: under water loaded, a bright band when the hull rides light
    "m_ship_white": (_s(214, 210, 198), 0.45, 0.0),
    "m_ship_cream": (_s(196, 180, 140), 0.50, 0.0),
    "m_ship_buff": (_s(176, 140, 82), 0.50, 0.0),     # masts, derricks, ventilators of the 1930s
    "m_ship_black": (_s(24, 24, 25), 0.55, 0.0),
    "m_ship_red": (_s(140, 34, 26), 0.50, 0.0),
    "m_ship_oxide": (_s(112, 50, 34), 0.60, 0.0),     # red oxide: old ironwork (cranes), the insides of holds
    "m_ship_grey": (_s(108, 112, 112), 0.55, 0.0),
    "m_ship_deck": (_s(116, 60, 42), 0.78, 0.0),       # red-brown steel deck paint, walked on
    "m_ship_green": (_s(50, 90, 60), 0.55, 0.0),      # deck green (hatch coamings, winches)
    "m_ship_blue": (_s(28, 52, 86), 0.50, 0.0),
    "m_ship_yellow": (_s(196, 150, 30), 0.50, 0.0),   # safety yellow (2040, cranes, edges)
    "m_ship_dark": (_s(52, 56, 58), 0.6, 0.0),        # dark grey machinery
    "m_box_red": (_s(140, 50, 36), 0.60, 0.0),
    "m_box_blue": (_s(38, 68, 104), 0.60, 0.0),
    "m_box_green": (_s(48, 90, 64), 0.60, 0.0),
    "m_box_grey": (_s(140, 142, 140), 0.60, 0.0),
    "m_box_orange": (_s(186, 98, 40), 0.60, 0.0),
    "m_box_white": (_s(200, 198, 190), 0.60, 0.0),
    "m_box_brown": (_s(96, 64, 46), 0.60, 0.0),
    "m_box_teal": (_s(34, 108, 112), 0.60, 0.0),
    "m_timber_deck": (_s(124, 100, 72), 0.80, 0.0),   # pine deck, oiled and walked on: honey brown (the timber class silvers it a little)
    "m_timber_tar": (_s(30, 26, 22), 0.62, 0.0),      # tarred planking
    "m_timber_oak": (_s(104, 84, 62), 0.80, 0.0),     # bare oak: rubbing strakes, tillers, gates
    "m_timber_dark": (_s(58, 46, 36), 0.80, 0.0),
    "m_paint_boat_livery": (_s(200, 196, 186), 0.42, 0.0),   # near white: a narrowboat's cabin livery, tinted per company
    "m_paint_boat_livery2": (_s(222, 216, 200), 0.40, 0.0),  # near white: the company's secondary (paint_slot2): the cabin's lining
    "m_paint_boat_red": (_s(152, 34, 26), 0.38, 0.0),      # coach enamels as the canal carriers kept them: deep, glossy, honest
    "m_paint_boat_green": (_s(24, 86, 52), 0.38, 0.0),
    "m_paint_boat_cream": (_s(212, 190, 140), 0.40, 0.0),
    "m_paint_boat_blue": (_s(30, 66, 132), 0.38, 0.0),
    "m_paint_boat_yellow": (_s(210, 160, 52), 0.38, 0.0),  # ochre-yellow lining and diamonds
    "m_rope_white": (_s(214, 206, 184), 0.90, 0.0),
    "m_paint_boat_varnish": (_s(118, 62, 28), 0.30, 0.0),  # varnished teak and mahogany: wheelhouses, deckhouses, hatch slides
    "m_timber_tar_tarp": (_s(36, 58, 42), 0.70, 0.0),       # green tarpaulin over hatch boards (class tar: no pale film)
    "m_ship_hatch": (_s(58, 98, 76), 0.55, 0.0),            # painted steel hatch covers, Rhine green
    "m_coal": (_s(22, 21, 20), 0.62, 0.0),                  # loads: not weathered (they are the cargo)
    "m_load_ore": (_s(104, 52, 34), 0.85, 0.0),
    "m_load_grain": (_s(198, 162, 92), 0.88, 0.0),
    "m_load_planks": (_s(196, 160, 104), 0.80, 0.0),        # fresh sawn softwood, yellow-white
    "m_load_planks_grey": (_s(138, 132, 120), 0.85, 0.0),   # boards weathered on the quay
    "m_load_planks_red": (_s(156, 92, 62), 0.80, 0.0),      # redwood
    "m_load_wood_end": (_s(196, 164, 112), 0.85, 0.0),
    "m_bark": (_s(72, 60, 46), 0.92, 0.0),         # scrubbed cotton: the boat's pride (strings, fenders, Turk's heads, the tail)
    "m_timber_tar_cloth": (_s(20, 19, 18), 0.88, 0.0),      # tarred cloths (class tar: stays black, no pale film)
    "m_paint_boat_black": (_s(24, 24, 24), 0.45, 0.0),
    "m_canvas": (_s(92, 84, 64), 0.92, 0.0),          # tarpaulin, weathered
    "m_canvas_tar": (_s(38, 37, 34), 0.75, 0.0),      # tarred black sheeting (narrowboat cloths, hatch tarpaulins)
    "m_canvas_tan": (_s(112, 56, 34), 0.92, 0.0),     # tanned (barked) sail cloth
    "m_canvas_white": (_s(222, 216, 198), 0.90, 0.0), # awning canvas, bleached
    "m_rope": (_s(128, 108, 78), 0.90, 0.0),
    "m_rope_dark": (_s(60, 52, 40), 0.90, 0.0),
    "m_iron": (_s(52, 50, 48), 0.55, 0.55),
    "m_iron_paint": (_s(34, 34, 34), 0.5, 0.0),
    "m_solar": (_s(22, 28, 40), 0.12, 0.2),
    "glass_ship": (_s(14, 18, 20), 0.05, 0.0),
    "foliage_weeds": (_s(128, 146, 66), 0.9, 0.0),            # grass, plantain and willowherb in the joints and along the edges
    "emit_nav_red": (_s(255, 30, 20), 0.3, 0.0),
    "emit_nav_green": (_s(20, 255, 80), 0.3, 0.0),
    "emit_nav_white": (_s(255, 240, 210), 0.3, 0.0),
    "emit_cabin": (_s(255, 196, 120), 0.3, 0.0),
}
for _k, _v in MATS.items():
    S.MATERIALS.setdefault(_k, _v)
# micro surfaces (rolling/surf.py's scheme, written into every sidecar's `surfaces`): (texture, albedo gain, normal, roughness spread, rotate)
# from the world library until the ships' own swatches (art/2d/night3/ships) are built into C:\ttd\textures\ships
SURF = {
    "m_hull_paint": ("wrought_iron_paint", 0.55, 0.30, 1.0, False), "m_hull_paint2": ("wrought_iron_paint", 0.45, 0.30, 1.0, False), "m_hull_black": ("wrought_iron_paint", 0.55, 0.30, 1.0, False),
    "m_hull_boot": ("wrought_iron_paint", 0.45, 0.25, 1.0, False), "nosnow_hull_under": ("wrought_iron_paint", 0.6, 0.3, 1.0, False),
    "m_ship_white": ("wrought_iron_paint", 0.45, 0.22, 1.0, False), "m_ship_cream": ("wrought_iron_paint", 0.5, 0.22, 1.0, False),
    "m_ship_buff": ("wrought_iron_paint", 0.5, 0.22, 1.0, False), "m_ship_black": ("wrought_iron_paint", 0.5, 0.25, 1.0, False),
    "m_ship_red": ("wrought_iron_paint", 0.5, 0.25, 1.0, False), "m_ship_deck": ("wrought_iron_paint", 0.8, 0.4, 1.0, False),
    "m_ship_green": ("wrought_iron_paint", 0.5, 0.25, 1.0, False), "m_ship_grey": ("wrought_iron_paint", 0.5, 0.25, 1.0, False),
    "m_timber_deck": ("timber_weathered", 0.85, 1.0, 0.8, True), "m_timber_tar": ("timber_dark", 0.7, 1.0, 0.8, True),
    "m_timber_oak": ("timber_weathered", 0.8, 1.0, 0.8, True), "m_timber_dark": ("timber_dark", 0.8, 1.0, 0.8, True),
    "m_paint_boat_livery": ("planks_painted_cream", 0.45, 0.6, 0.8, True), "m_paint_boat_livery2": ("planks_painted_cream", 0.4, 0.6, 0.8, True), "m_paint_boat_green": ("planks_painted_green", 0.5, 0.6, 0.8, True),
    "m_paint_boat_cream": ("planks_painted_cream", 0.5, 0.6, 0.8, True), "m_paint_boat_red": ("planks_painted_green", 0.35, 0.6, 0.8, True),
    "m_canvas_tar": ("cinder_ash", 0.5, 0.5, 0.6, False), "m_canvas": ("cinder_ash", 0.4, 0.5, 0.6, False),
    "m_timber_tar_cloth": ("cinder_ash", 0.15, 0.5, 0.6, False),
}
SURF_SHIPS = {      # the same slots on the ships' own swatches, once surfaces_build.py has made them
    "m_hull_paint": ("hull_steel_painted", 0.55, 0.35, 1.0, False), "m_hull_paint2": ("hull_steel_painted", 0.45, 0.35, 1.0, False), "m_hull_black": ("hull_steel_painted", 0.6, 0.35, 1.0, False),
    "m_hull_boot": ("hull_steel_painted", 0.45, 0.3, 1.0, False), "nosnow_hull_under": ("hull_steel_red", 0.6, 0.35, 1.0, False),
    "m_ship_white": ("paint_white_superstructure", 0.5, 0.25, 1.0, False), "m_ship_cream": ("paint_white_superstructure", 0.5, 0.25, 1.0, False),
    "m_ship_buff": ("paint_white_superstructure", 0.5, 0.25, 1.0, False), "m_ship_red": ("hull_steel_painted", 0.45, 0.3, 1.0, False), "m_ship_oxide": ("hull_steel_rusty", 0.5, 0.4, 1.0, False),
    "m_ship_black": ("hull_steel_painted", 0.5, 0.3, 1.0, False), "m_ship_green": ("hull_steel_painted", 0.45, 0.3, 1.0, False),
    "m_ship_grey": ("hull_steel_painted", 0.5, 0.3, 1.0, False), "m_ship_blue": ("hull_steel_painted", 0.45, 0.3, 1.0, False),
    "m_ship_deck": ("hull_steel_rusty", 0.6, 0.45, 1.0, False), "m_ship_dark": ("hull_steel_painted", 0.5, 0.3, 1.0, False),
    "m_timber_tar": ("timber_tarred", 0.8, 1.0, 0.8, False), "m_timber_deck": ("deck_planks", 0.85, 1.0, 0.8, False),
    "m_timber_oak": ("lock_gate_timber", 0.8, 1.0, 0.8, False), "m_timber_dark": ("timber_tarred", 0.6, 0.8, 0.8, False),
    "m_box_red": ("container_side", 0.3, 0.35, 0.6, False), "m_box_blue": ("container_side", 0.3, 0.35, 0.6, False),
    "m_box_green": ("container_side", 0.3, 0.35, 0.6, False), "m_box_grey": ("container_side", 0.3, 0.35, 0.6, False),
    "m_box_orange": ("container_side", 0.3, 0.35, 0.6, False), "m_box_white": ("container_side", 0.3, 0.35, 0.6, False),
    "m_box_brown": ("container_side", 0.3, 0.35, 0.6, False),
}
try:
    import surf as _surf
    _find0 = _surf.find

    def _find(name):        # the ships' own library first, then rolling's and the world's
        e = _surf._lib_index("ships").get(name)
        d = os.path.join(_surf.TEX, "ships", name)
        if e and os.path.exists(os.path.join(d, "albedo.png")):
            return d, e
        return _find0(name)
    _surf.find = _find
    for _k, _v in SURF.items():
        _ship = SURF_SHIPS.get(_k)
        _surf.SURFACES[_k] = _ship if (_ship and _find(_ship[0])[0]) else _v
    for _k, _v in SURF_SHIPS.items():
        if _k not in _surf.SURFACES and _find(_v[0])[0]:
            _surf.SURFACES[_k] = _v
except Exception as _e:  # noqa: BLE001
    print("ships: no surf", _e)

NB, RB, ST, BR = "nosnow_black", "nosnow_rubber", "nosnow_steel", "m_brass"
IRON = "m_iron"


def init():
    rs.init()
    for k in MATS:
        rs.material(k)


# ------------------------------------------------------------------ profiles

def prof(points, sigma=0.0):
    """f(y) from control points [(y, value)], linear between them, softened by a gaussian of sigma metres."""
    P = sorted(points)
    ys = np.array([p[0] for p in P], np.float64)
    vs = np.array([p[1] for p in P], np.float64)
    if sigma <= 0 or len(P) < 2:
        return lambda y: np.interp(y, ys, vs)
    st = min(0.01, sigma / 6)
    g = np.arange(ys[0] - 4 * sigma, ys[-1] + 4 * sigma, st)
    v = np.interp(g, ys, vs)
    k = np.arange(-int(3 * sigma / st), int(3 * sigma / st) + 1) * st
    w = np.exp(-0.5 * (k / sigma) ** 2)
    w /= w.sum()
    pad = len(k) // 2
    vp = np.concatenate([np.full(pad, v[0]), v, np.full(pad, v[-1])])
    sm = np.convolve(vp, w, mode="valid")
    return lambda y: np.interp(y, g, sm)


def ss(a, b, x):
    t = np.clip((np.asarray(x, np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


# ------------------------------------------------------------------ the hull

class Hull:
    """A lofted hull. Profiles are [(y, value)] from the bow (y = -L/2) to the stern (+L/2):
      sheer   z of the deck edge (where the topsides meet the deck)
      keel    z of the keel (negative under the hull; it rises to the stem at the bow, to the counter at the stern)
      bw      half-breadth at the waterline knuckle (z = 0, or just above the keel where the keel is above water)
      bd      half-breadth at the deck edge
      full    the bottom's superellipse exponent (2 round, 6..10 a hard flat-bottomed bilge, 1.3 a V)
    flare     how the topsides run out to the deck edge (1 straight, 2 a flared bow curve)
    camber    the deck's rise at the centre line (m)
    boot      boot-topping band height above the waterline (m), a row of its own
    strakes   strake (plank) width up the topsides (m); every other strake stands `lap` proud
    frame     frame spacing (m) for the dish between ribs, `dish` its depth (0 = none: timber)
    step      station spacing (m); ends are refined automatically
    """

    def __init__(self, L, sheer, keel, bw, bd, full, flare=1.4, camber=0.08, boot=0.30, strakes=0.9, lap=0.010, frame=0.6, dish=0.0,
                 step=0.25, bot_n=9, deck_n=4, sig=0.0, top_dz=0.30, breaks=(), tumble=None, holds=()):
        self.L = L
        self.y0, self.y1 = -L / 2, L / 2
        sg = sig if isinstance(sig, dict) else {}
        s0 = 0.0 if isinstance(sig, dict) else sig
        self.sheer = prof(sheer, sg.get("sheer", s0))
        self.keel = prof(keel, sg.get("keel", s0))
        self.bw = prof(bw, sg.get("bw", s0))
        self.bd = prof(bd, sg.get("bd", s0))
        self.full = prof(full, sg.get("full", s0))
        self.tumble = prof(tumble) if tumble else None      # [(y, frac)]: topsides lean IN above this fraction (tumblehome)
        self.flare, self.camber, self.boot = flare, camber, boot
        self.strakes, self.lap, self.frame, self.dish = strakes, lap, frame, dish
        self.step, self.bot_n, self.deck_n = step, bot_n, deck_n
        self.breaks = list(breaks)
        # open holds [(y0, y1, z_floor, gunwale width)]: the deck rows dive into the hold (inner side, floor) between y0 and y1
        self.holds = list(holds)
        for (a, b, _zf, _gw) in self.holds:
            self.breaks += [a - 0.02, a, a + 0.02, b - 0.02, b, b + 0.02]
        # the topsides' rows, as fractions of the freeboard at midships
        Hm = float(self.sheer(0.0) - max(0.0, float(self.keel(0.0)) + 0.02))
        self.Hm = Hm
        rows = [0.0]
        if 0.05 < boot < Hm - 0.1:
            rows.append(boot / Hm)
        z = boot
        laps = []
        if strakes:
            k = 1
            while boot + k * strakes < Hm - 0.12:
                laps.append((boot + k * strakes) / Hm)
                k += 1
        fill = sorted(set(np.round(np.linspace(0, 1, max(2, int(math.ceil(Hm / top_dz))) + 1), 4)) | set(np.round(laps, 4)) | set(np.round(rows, 4)))
        fill = [f for f in fill if f >= rows[-1] - 1e-6]
        self.top_f = []                    # (fraction, strake index) ; a lap appears twice (both strakes)
        si = 0
        out = []
        for f in sorted(set(rows[:-1]) | set(fill)):
            if any(abs(f - l) < 1e-5 for l in laps):
                out.append((f, si))
                si += 1
                out.append((f, si))
            else:
                out.append((f, si))
        self.top_f = out
        self.laps = laps
        self.NB = bot_n
        self.NT = len(self.top_f)
        self.R_WL = bot_n - 1                       # the waterline row
        self.R_DECK = self.R_WL + self.NT - 1       # the deck edge row
        self.NR = self.R_DECK + 1 + deck_n          # ... and the deck to the centre line

    # -- sections
    def _zw(self, y):
        zk, zd = float(self.keel(y)), float(self.sheer(y))
        return min(max(0.0, zk + 0.02), zd - 0.05)

    def section(self, y):
        """(X[NR], Z[NR]) of the +X half at y: keel centre, bottom, waterline, topsides, deck edge, deck to the centre."""
        zk, zd = float(self.keel(y)), float(self.sheer(y))
        zw = self._zw(y)
        zk = min(zk, zw - 0.01)
        bw, bd, n = max(float(self.bw(y)), 0.004), max(float(self.bd(y)), 0.004), max(float(self.full(y)), 0.6)
        X, Z = [], []
        for k in range(self.NB):
            t = (math.pi / 2) * k / (self.NB - 1)
            X.append(bw * math.sin(t) ** (2.0 / n))
            Z.append(zw + (zk - zw) * math.cos(t) ** (2.0 / n))
        X[0] = 0.0
        H = zd - zw
        tb = float(self.tumble(y)) if self.tumble else 2.0
        for i, (f, si) in enumerate(self.top_f):
            if i == 0:
                continue
            g = 1.0 if f >= 0.999 else f * min(1.0, self.Hm / max(H, 1e-6))
            z = zw + H * g
            s = g
            x = bw + (bd - bw) * s ** self.flare
            if s > tb:
                x -= 0.08 * bd * ((s - tb) / max(1.0 - tb, 1e-3)) ** 2
            if self.dish > 0 and 0.02 < s < 0.98:
                ph = 0.5 - 0.5 * math.cos(2 * math.pi * (y - self.y0) / self.frame)
                x -= self.dish * ph * math.sin(math.pi * s) ** 0.6 * min(1.0, bd / 1.0)
            if si % 2 == 1:
                x += self.lap * min(1.0, bd / 0.3)
            X.append(x)
            Z.append(z)
        hf, zf, gw = self.hold_at(y)
        for k in range(1, self.deck_n + 1):
            x = bd * (1.0 - k / self.deck_n)
            zdk = zd + self.camber * min(1.0, bd / 2.0) * (1.0 - (x / bd) ** 2)
            if hf > 0:
                xi = max(bd - gw, 0.0)
                hx = [xi, xi - 0.002, xi - 0.004] + [0.0] * 8
                hz = [zd, zd - 0.5 * (zd - zf), zf] + [zf] * 8
                if k == self.deck_n:
                    hx_, hz_ = 0.0, zf
                else:
                    hx_, hz_ = hx[k - 1], hz[k - 1]
                    if k > 3:
                        hx_ = xi * (1.0 - (k - 3) / (self.deck_n - 3))
                        hz_ = zf
                x = x + (hx_ - x) * hf
                zdk = zdk + (hz_ - zdk) * hf
            X.append(x)
            Z.append(zdk)
        X[-1] = 0.0
        return np.array(X), np.array(Z)

    def hold_at(self, y):
        for (a, b, zf, gw) in self.holds:
            if a - 0.02 <= y <= b + 0.02:
                return float(ss(a - 0.021, a + 0.001, y) * (1 - ss(b - 0.001, b + 0.021, y))), zf, gw
        return 0.0, 0.0, 0.0

    def stations(self):
        ys = set(np.round(np.linspace(self.y0, self.y1, int(round(self.L / self.step)) + 1), 4))
        fine = min(self.step, 0.12)
        for a, b in ((self.y0, self.y0 + min(3.0, self.L * 0.12)), (self.y1 - min(2.0, self.L * 0.08), self.y1)):
            ys.update(np.round(np.arange(a, b, fine), 4))
        if self.dish > 0:
            q = self.frame / 4.0
            ys.update(np.round(np.arange(self.y0, self.y1, q), 4))
        for b in self.breaks:
            ys.add(round(b, 4))
        return sorted(y for y in ys if self.y0 - 1e-6 <= y <= self.y1 + 1e-6)

    def side_x(self, y, z):
        """x of the outside of the +X topsides (or bottom) at (y, z)."""
        X, Z = self.section(y)
        i1 = self.R_DECK + 1
        zz, xx = Z[:i1], X[:i1]
        o = np.argsort(zz, kind="stable")
        return float(np.interp(z, zz[o], xx[o]))

    def deck_z(self, y, x=0.0):
        X, Z = self.section(y)
        i0 = self.R_DECK
        xs, zs = X[i0:][::-1], Z[i0:][::-1]
        return float(np.interp(abs(x), xs, zs))

    def build(self, top="m_hull_paint", deck="m_ship_deck", under="nosnow_hull_under", boot="m_hull_boot", slot_fn=None, name="hull",
              cap_front=None, cap_rear=None):
        """The closed skin. slot_fn(ym, zm, row) may override a strip's slot (return None to keep the default)."""
        st = self.stations()
        NR = self.NR
        m = 2 * NR - 2
        V = []
        for y in st:
            X, Z = self.section(y)
            for k in range(NR):
                V.append((X[k], y, Z[k]))
            for k in range(NR - 2, 0, -1):
                V.append((-X[k], y, Z[k]))
        F, FS = [], []

        def row_of(k):
            return k if k < NR - 1 else (m - k - 1)
        boot_row = self.R_WL + 1 if self.boot > 0.05 else None
        for j in range(len(st) - 1):
            o, n_ = j * m, (j + 1) * m
            ym = (st[j] + st[j + 1]) / 2
            for k in range(m):
                k1 = (k + 1) % m
                F.append((o + k, n_ + k, n_ + k1, o + k1))
                r = row_of(k)
                zm = (V[o + k][2] + V[o + k1][2]) * 0.5
                if r >= self.R_DECK:
                    s = deck
                elif r < self.R_WL or zm < -0.02:
                    s = under
                elif boot_row is not None and r < boot_row + 0 and r == self.R_WL:
                    s = boot
                else:
                    s = top
                if slot_fn:
                    s = slot_fn(ym, zm, r) or s
                FS.append(s)
        last = (len(st) - 1) * m
        F.append(tuple(range(m)))
        FS.append(cap_front or top)
        F.append(tuple(last + k for k in reversed(range(m))))
        FS.append(cap_rear or top)
        ob = rs.mesh(name, V, F, top, "hull", True, FS)
        bm = bmesh.new()
        bm.from_mesh(ob.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
        bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=1e-5)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(ob.data)
        bm.free()
        ob.data.update()
        rs.sharp(ob, 40.0)
        self.st = st
        return ob

    # -- things that follow the hull
    def edge_path(self, y0, y1, side=1, dz=0.0, inset=0.0, n=None):
        ys = [y for y in self.stations() if y0 <= y <= y1]
        if n:
            ys = list(np.linspace(y0, y1, n))
        return [(side * (float(self.bd(y)) - inset), y, float(self.sheer(y)) + dz) for y in ys]

    def bulwark(self, y0, y1, h, t=0.05, slot=None, cap="m_ship_deck", rail=None, name="bulwark", ends=True, flare_out=0.0):
        """A bulwark on the deck edge from y0 to y1 (both sides), h high, t thick, its outside flush with the topsides; joins at
        the stem when y0 is the bow. rail: (w, h, slot) a capping rail on top."""
        slot = slot or "m_hull_paint"
        ys = [y for y in self.stations() if y0 - 1e-6 <= y <= y1 + 1e-6]
        out = []
        for side in (1, -1):
            V, F, FS = [], [], []
            for y in ys:
                b = float(self.bd(y))
                z = float(self.sheer(y))
                bt = max(b - t, 0.0)
                V += [(side * b, y, z - 0.03), (side * (b + flare_out), y, z + h), (side * (bt + flare_out), y, z + h), (side * bt, y, z - 0.03)]
            for j in range(len(ys) - 1):
                o, q = 4 * j, 4 * (j + 1)
                for a, s in ((0, slot), (1, cap), (2, slot)):
                    F.append((o + a, q + a, q + a + 1, o + a + 1) if side > 0 else (o + a + 1, q + a + 1, q + a, o + a))
                    FS.append(s)
            if ends:
                for o in (0, 4 * (len(ys) - 1)):
                    F.append((o, o + 1, o + 2, o + 3))
                    FS.append(slot)
            ob = rs.mesh(f"{name}_{'r' if side > 0 else 'l'}", V, F, slot, "bulwark", False, FS)
            rs.recalc(ob)
            out.append(ob)
            if rail:
                w, rh, rsl = rail
                pts = [(side * (float(self.bd(y)) - t / 2 + flare_out), y, float(self.sheer(y)) + h + rh / 2) for y in ys[::2] + ([ys[-1]] if len(ys) % 2 == 0 else [])]
                out.append(rs.bar(pts, w, rh, rsl, 0.008, name + "_rail", "bulwark", up=(0, 0, 1)))
        return out

    def strake_bar(self, y0, y1, z, r=0.06, slot="m_timber_oak", name="rubbing", flat=False, w=None, h=None, step=0.4):
        """A rubbing strake or fender band along both sides at height z (half round when not flat)."""
        out = []
        ys = list(np.arange(y0, y1, step)) + [y1]
        for side in (1, -1):
            pts = [(side * (self.side_x(y, z) + (r * 0.45 if not flat else (w or 0.1) * 0.4)), y, z) for y in ys]
            if flat:
                out.append(rs.bar(pts, w or 0.1, h or 0.14, slot, 0.012, name, "strakes", up=(0, 0, 1)))
            else:
                out.append(rs.tube(pts, r, slot, 8, name=name, part="strakes"))
        return out


# ------------------------------------------------------------------ fittings

def bollard(x, y, z, r=0.09, h=0.32, double=True, slot="m_ship_black", name="bollard", along="Y"):
    """A pair of bitts (or one) on a base plate."""
    o = []
    d = 0.32 if double else 0.0
    offs = (-d / 2, d / 2) if double else (0.0,)
    for k in offs:
        cx, cy = (x, y + k) if along == "Y" else (x + k, y)
        p = [(0, z - 0.01), (r * 1.05, z - 0.01), (r, z + 0.02), (r * 0.92, z + h * 0.8), (r * 1.18, z + h * 0.86), (r * 1.18, z + h), (r * 0.6, z + h + 0.012), (0, z + h + 0.015)]
        b = rs.revolve(p, "Z", (cx, cy, 0), 14, slot, name, "fittings")
        o.append(b)
    ax0, ax1 = (x - r * 1.4, x + r * 1.4) if along == "Y" else (x - d / 2 - r * 1.5, x + d / 2 + r * 1.5)
    ay0, ay1 = (y - d / 2 - r * 1.5, y + d / 2 + r * 1.5) if along == "Y" else (y - r * 1.4, y + r * 1.4)
    o.append(rs.box(ax0, ax1, ay0, ay1, z - 0.02, z + 0.025, slot, 0.006, name + "_base", "fittings"))
    return o


def cleat(x, y, z, L=0.3, slot="m_ship_black", along="Y"):
    pts = [(x, y - L / 2, z + 0.06), (x, y - L * 0.3, z + 0.075), (x, y + L * 0.3, z + 0.075), (x, y + L / 2, z + 0.06)] if along == "Y" else \
        [(x - L / 2, y, z + 0.06), (x - L * 0.3, y, z + 0.075), (x + L * 0.3, y, z + 0.075), (x + L / 2, y, z + 0.06)]
    o = [rs.tube(pts, 0.022, slot, 8, name="cleat", part="fittings")]
    o.append(rs.box(x - 0.03, x + 0.03, y - 0.03, y + 0.03, z - 0.01, z + 0.07, slot, 0.006, "cleat_post", "fittings"))
    return o


def rail(points, h=1.0, posts=1.5, r=0.022, slot="m_ship_white", rows=2, name="rail"):
    """Stanchions and rails along a path of deck points (x, y, z)."""
    o = []
    P = np.array(points, np.float64)
    seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
    s = np.concatenate([[0], np.cumsum(seg)])
    n = max(2, int(s[-1] / posts) + 1)
    for t in np.linspace(0, s[-1], n):
        p = np.array([np.interp(t, s, P[:, i]) for i in range(3)])
        o.append(rs.tube([tuple(p + (0, 0, -0.02)), tuple(p + (0, 0, h))], r, slot, 6, name=name + "_post", part="rails"))
    for k in range(rows):
        f = (k + 1) / rows
        o.append(rs.tube([tuple(q + (0, 0, h * f)) for q in P], r * (0.9 if k < rows - 1 else 1.1), slot, 6, name=name, part="rails"))
    return o


def porthole(hull_or_x, y, z, r=0.17, side=1, slot_rim=BR, name="port"):
    """A round porthole: a brass rim standing proud of the side, dark glass in it. hull_or_x: a Hull or the side's x."""
    x = hull_or_x.side_x(y, z) if isinstance(hull_or_x, Hull) else float(hull_or_x)
    p_rim = [(r * 0.78, -0.02), (r * 1.18, -0.02), (r * 1.22, 0.012), (r * 1.08, 0.028), (r * 0.82, 0.028), (r * 0.78, -0.02)]
    p_gl = [(0, 0.0), (r * 0.80, 0.0), (r * 0.80, 0.012), (0, 0.014)]
    o = []
    for pr, sl, nm in ((p_rim, slot_rim, name + "_rim"), (p_gl, "glass_ship", name + "_glass")):
        ob = rs.revolve(pr, "X", (0, 0, 0), 16, sl, nm, "ports")
        if side < 0:
            ob.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
            ob.data.flip_normals()
        rs.move(ob, x * side if side > 0 else -abs(x), y, z)
        o.append(ob)
    return o


def window_row(x_face, y0, y1, z0, z1, n, side=1, frame="m_ship_white", gap=0.12, r=0.04, name="win", depth=0.035):
    """A row of n rectangular windows on a flat side at x = x_face (side +1 faces +X): dark glass set back, a frame proud."""
    o = []
    w = (y1 - y0 - gap * (n - 1)) / n
    for k in range(n):
        a = y0 + k * (w + gap)
        fr = "+X" if side > 0 else "-X"
        at = x_face * side if side > 0 else -abs(x_face)
        o.append(rs.plate(rs.rect(a, z0, a + w, z1, r), 0.03, "glass_ship", fr, at + side * 0.005, name=name, part="windows", chamfer=0.003, grid=0.0))
        o.append(rs.tube([(at + side * 0.012, a, z0), (at + side * 0.012, a + w, z0), (at + side * 0.012, a + w, z1), (at + side * 0.012, a, z1)], 0.016, frame, 5,
                         name=name + "_frame", part="windows", closed=True))
    return o


def window_row_y(y_face, x0, x1, z0, z1, n, toward=-1, frame="m_ship_white", gap=0.12, r=0.04, name="win_end"):
    """The same on an end face at y = y_face (toward -1 faces forward)."""
    o = []
    w = (x1 - x0 - gap * (n - 1)) / n
    fr = "-Y" if toward < 0 else "+Y"
    for k in range(n):
        a = x0 + k * (w + gap)
        o.append(rs.plate(rs.rect(a, z0, a + w, z1, r), 0.03, "glass_ship", fr, y_face + toward * 0.005, name=name, part="windows", chamfer=0.003, grid=0.0))
        yy = y_face + toward * 0.012
        o.append(rs.tube([(a, yy, z0), (a + w, yy, z0), (a + w, yy, z1), (a, yy, z1)], 0.016, frame, 5, name=name + "_frame", part="windows", closed=True))
    return o


def house(x0, x1, y0, y1, z0, z1, slot="m_ship_white", roof="m_ship_deck", r=0.12, name="house", roof_lip=0.05, top_camber=0.0):
    """A deckhouse: a slab with rounded vertical corners and a roof plate that overhangs a little."""
    out = [rs.plate([(x0, y0, r), (x1, y0, r), (x1, y1, r), (x0, y1, r)], z1 - z0, slot, "+Z", z1, name=name, part=name, chamfer=0.01, grid=0.5)]
    out.append(rs.plate([(x0 - roof_lip, y0 - roof_lip, r + roof_lip), (x1 + roof_lip, y0 - roof_lip, r + roof_lip), (x1 + roof_lip, y1 + roof_lip, r + roof_lip),
                         (x0 - roof_lip, y1 + roof_lip, r + roof_lip)], 0.06, roof, "+Z", z1 + 0.06 + top_camber, name=name + "_roof", part=name, chamfer=0.012, grid=0.6))
    return out


def funnel(x, y, z0, z1, a, b, rake=8.0, slot="m_ship_buff", top_slot="m_ship_black", band=0.9, n=28, name="funnel", lip=True):
    """An elliptical funnel (half axes a across, b along), raked aft by `rake` degrees; a black top band of height `band`."""
    rows = 16
    V, F, FS = [], [], []
    tr = math.tan(math.radians(rake))
    for i in range(rows + 1):
        z = z0 + (z1 - z0) * i / rows
        for k in range(n):
            t = 2 * math.pi * k / n
            V.append((x + a * math.cos(t), y + b * math.sin(t) + (z - z0) * tr, z))
    for i in range(rows):
        zm = z0 + (z1 - z0) * (i + 0.5) / rows
        for k in range(n):
            k1 = (k + 1) % n
            F.append((i * n + k, i * n + k1, (i + 1) * n + k1, (i + 1) * n + k))
            FS.append(top_slot if zm > z1 - band else slot)
    # the top: a dark inner lip and a soot-black throat
    top = rows * n
    ci = len(V)
    for k in range(n):
        t = 2 * math.pi * k / n
        V.append((x + (a - 0.05) * math.cos(t), y + (b - 0.05) * math.sin(t) + (z1 - z0) * tr, z1))
    for k in range(n):
        k1 = (k + 1) % n
        F.append((top + k, top + k1, ci + k1, ci + k))
        FS.append(top_slot)
    cj = len(V)
    for k in range(n):
        t = 2 * math.pi * k / n
        V.append((x + (a - 0.05) * math.cos(t), y + (b - 0.05) * math.sin(t) + (z1 - 0.6 - z0) * tr, z1 - 0.6))
    for k in range(n):
        k1 = (k + 1) % n
        F.append((ci + k, ci + k1, cj + k1, cj + k))
        FS.append(NB)
    F.append(tuple(cj + k for k in reversed(range(n))))
    FS.append(NB)
    ob = rs.mesh(name, V, F, slot, "funnel", True, FS)
    rs.recalc(ob)
    rs.sharp(ob, 50.0)
    out = [ob]
    if lip:
        pts = [(x + (a + 0.02) * math.cos(2 * math.pi * k / n), y + (b + 0.02) * math.sin(2 * math.pi * k / n) + (z1 - z0) * tr, z1 - 0.03) for k in range(n)]
        out.append(rs.tube(pts, 0.03, top_slot, 6, name=name + "_lip", part="funnel", closed=True))
    return out


def vent(x, y, z0, h, r=0.16, face=-1, slot="m_ship_buff", inside="m_ship_red", name="vent"):
    """A cowl ventilator: a pipe from the deck turning into a bell mouth that faces along Y (face -1 forward)."""
    o = [rs.revolve([(0, z0 - 0.02), (r * 1.25, z0 - 0.02), (r * 1.25, z0 + 0.04), (r, z0 + 0.06), (r, z0 + h), (0, z0 + h)], "Z", (x, y, 0), 16, slot, name, "vents")]
    # the bend and the mouth: a lathe about X tilted
    bell = rs.revolve([(r * 0.85, -0.02), (r, -0.02), (r * 1.3, 0.22), (r * 1.75, 0.42), (r * 1.85, 0.44), (r * 1.6, 0.42), (r * 1.15, 0.22), (r * 0.85, 0.02)],
                      "Y", (0, 0, 0), 18, slot, name + "_bell", "vents")
    if face > 0:
        bell.data.transform(Matrix.Scale(-1, 4, (0, 1, 0)))
        bell.data.flip_normals()
    rs.move(bell, x, y + face * 0.05, z0 + h + r * 0.9)
    o.append(bell)
    o.append(rs.tube([(x, y, z0 + h - 0.05), (x, y, z0 + h + r * 0.5), (x, y + face * 0.1, z0 + h + r * 0.95)], r, slot, 14, name=name + "_bend", part="vents"))
    disk = rs.revolve([(0, 0.0), (r * 1.6, 0.0), (r * 1.6, 0.01), (0, 0.01)], "Y", (0, 0, 0), 16, inside, name + "_throat", "vents")
    rs.move(disk, x, y + face * 0.3, z0 + h + r * 0.9)
    o.append(disk)
    return o


def mast(x, y, z0, z1, r0, r1, slot="m_ship_buff", name="mast", rake=0.0):
    tr = math.tan(math.radians(rake))
    p = [(0, z0 - 0.05), (r0, z0 - 0.05), (r0, z0), (r1, z1), (r1 * 0.6, z1 + 0.04), (0, z1 + 0.05)]
    ob = rs.revolve(p, "Z", (0, 0, 0), 12, slot, name, "masts")
    if rake:
        ob.data.transform(Matrix.Translation((0, 0, z0)) @ Matrix.Shear("XZ", 4, (0, tr)) @ Matrix.Translation((0, 0, -z0)) if False else Matrix.Identity(4))
        for v in ob.data.vertices:
            v.co.y += (v.co.z - z0) * tr
    rs.move(ob, x, y, 0)
    return ob


def stay(p0, p1, r=0.009, slot="m_iron", sag=0.0, n=8, name="stay"):
    P0, P1 = np.array(p0, float), np.array(p1, float)
    pts = []
    for k in range(n + 1):
        t = k / n
        q = P0 + (P1 - P0) * t
        q[2] -= sag * 4 * t * (1 - t)
        pts.append(tuple(q))
    return rs.tube(pts, r, slot, 5, name=name, part="rigging")


def tyre_fender(x, y, z, r=0.32, side=1, name="tyre", rope_to=None):
    """An old lorry tyre hung on the side as a fender, its rope up to rope_to (a point on the bulwark)."""
    p = [(r * 0.55, -0.1), (r * 0.92, -0.11), (r, -0.06), (r, 0.06), (r * 0.92, 0.11), (r * 0.55, 0.1), (r * 0.5, 0.0), (r * 0.55, -0.1)]
    t = rs.revolve(p, "X", (0, 0, 0), 18, RB, name, "fenders")
    rs.move(t, x + side * 0.11, y, z)
    o = [t]
    if rope_to is not None:
        o.append(rs.tube([(x + side * 0.12, y, z + r * 0.95), tuple(rope_to)], 0.012, "m_rope_dark", 5, name=name + "_rope", part="fenders"))
    return o


def rope_fender(x, y, z, L=0.6, r=0.12, side=1, rope_to=None, slot="m_rope", name="fender"):
    """A sausage of woven rope (a bow or side fender) hanging on the side."""
    p = [(0, -L / 2), (r * 0.6, -L / 2 + 0.01), (r, -L / 2 + r * 0.6), (r, L / 2 - r * 0.6), (r * 0.6, L / 2 - 0.01), (0, L / 2)]
    f = rs.revolve(p, "Z", (0, 0, 0), 10, slot, name, "fenders")
    rs.move(f, x + side * r * 0.9, y, z)
    o = [f]
    if rope_to is not None:
        o.append(rs.tube([(x + side * r * 0.9, y, z + L / 2), tuple(rope_to)], 0.012, slot, 5, name=name + "_rope", part="fenders"))
    return o


def coil(x, y, z, r=0.28, turns=4, rr=0.016, slot="m_rope", name="coil"):
    """A coil of rope lying flaked on deck."""
    pts = []
    for k in range(turns * 18 + 1):
        a = 2 * math.pi * k / 18
        rad = r * (1.0 - 0.06 * (k / 18))
        pts.append((x + rad * math.cos(a), y + rad * math.sin(a), z + rr + rr * 1.6 * (k / 18) * 0.5))
    return rs.tube(pts, rr, slot, 5, name=name, part="ropes")


def tarp_load(x0, x1, y0, y1, z0, h, slot="m_canvas", name="tarp", ropes=5, rope_slot="m_rope_dark", sag=0.06, seed=1):
    """A tarpaulin pulled over a load: a domed, slightly sagging sheet with lashings across it."""
    rng = np.random.default_rng(seed)
    nx, ny = 10, max(6, int((y1 - y0) / 0.4))
    V, F = [], []
    for j in range(ny + 1):
        v = j / ny
        y = y0 + (y1 - y0) * v
        for i in range(nx + 1):
            u = i / nx
            x = x0 + (x1 - x0) * u
            dome = math.sin(math.pi * u) ** 0.55 * math.sin(math.pi * v) ** 0.25
            wob = sag * (0.5 + 0.5 * math.sin(y * 3.1 + 0.7 * i)) * dome + rng.uniform(-0.012, 0.012)
            V.append((x, y, z0 + h * dome - wob))
    for j in range(ny):
        for i in range(nx):
            a = j * (nx + 1) + i
            F.append((a, a + 1, a + nx + 2, a + nx + 1))
    ob = rs.mesh(name, V, F, slot, "load", True)
    rs.recalc(ob)
    o = [ob]
    for k in range(ropes):
        yy = y0 + (y1 - y0) * (k + 0.5) / ropes
        pts = []
        for i in range(nx + 1):
            u = i / nx
            x = x0 + (x1 - x0) * u
            dome = math.sin(math.pi * u) ** 0.55 * math.sin(math.pi * ((yy - y0) / (y1 - y0))) ** 0.25
            pts.append((x, yy, z0 + h * dome + 0.012))
        o.append(rs.tube(pts, 0.013, rope_slot, 5, name=name + "_lash", part="load"))
    return o


def ladder(x, y, z0, z1, w=0.4, side=1, slot="m_iron", name="ladder"):
    o = [rs.tube([(x, y - w / 2, z0), (x, y - w / 2, z1)], 0.016, slot, 6, name=name, part="ladders"),
         rs.tube([(x, y + w / 2, z0), (x, y + w / 2, z1)], 0.016, slot, 6, name=name, part="ladders")]
    for z in np.arange(z0 + 0.25, z1, 0.3):
        o.append(rs.tube([(x, y - w / 2, z), (x, y + w / 2, z)], 0.011, slot, 5, name=name + "_rung", part="ladders"))
    return o


def lifebuoy(x, y, z, side=1, name="lifebuoy"):
    p = [(0.26, -0.05), (0.36, -0.05), (0.38, 0.0), (0.36, 0.05), (0.26, 0.05), (0.24, 0.0), (0.26, -0.05)]
    ob = rs.revolve(p, "X", (0, 0, 0), 20, "m_ship_red", name, "fittings")
    rs.move(ob, x + side * 0.06, y, z)
    return [ob]


def anchor_pocket(H, y, z, side=1, name="hawse"):
    """A hawse pipe: a cast lip on the bow flare with the anchor's crown in it, and the chain's rust run down."""
    x = H.side_x(y, z)
    ob = rs.revolve([(0.14, -0.03), (0.24, -0.03), (0.26, 0.01), (0.2, 0.04), (0.14, 0.03), (0.14, -0.03)], "X", (0, 0, 0), 14, "m_iron", name, "anchors")
    if side < 0:
        ob.data.transform(Matrix.Scale(-1, 4, (1, 0, 0)))
        ob.data.flip_normals()
    rs.move(ob, side * x, y, z)
    o = [ob]
    st = rs.box(-0.08, 0.08, -0.3, 0.3, -0.06, 0.06, "m_iron", 0.01, name + "_anchor", "anchors")
    rs.move(st, side * (x + 0.04), y + 0.05, z - 0.18)
    o.append(st)
    return o


# ------------------------------------------------------------------ stories (vertex colour): what happened to this hull

def overlay_ok():
    try:
        import story
        story.overlay("streaks_rain")
        return True
    except Exception:  # noqa: BLE001
        return False


def _noise(P, f, seed):
    return (np.sin(P[:, 0] * f * 1.3 + seed) * np.sin(P[:, 1] * f + seed * 1.7) * 0.5 + np.sin(P[:, 1] * f * 0.37 + P[:, 2] * f * 2.1 + seed * 0.3) * 0.5)


def hull_story(H, rust_sources=(), scuffs=(), waterline=True, strength=1.0, seed=1, rust=(0.36, 0.16, 0.08), slime=(0.42, 0.50, 0.30), top_z=None):
    """A hull's own story, as story.mark functions: rust runs down the topsides from scuppers, hawse pipes and fixings
    (rust_sources [(y, z, side, length)]); fender scuffs, paint rubbed back where quays and lock walls bear (scuffs [(y0, y1,
    z0, z1)] both sides); a green-brown slime line just above the waterline that the bow wave washes."""
    import story
    marks = []
    have = overlay_ok()

    def st(u, v):
        return story.sample("streaks_rain", u, v, wrap_v=False) if have else 0.5 + 0.5 * np.sin(u * 40.0)

    def runs(P, N):
        m = np.zeros(len(P))
        side_face = np.abs(N[:, 0]) > 0.45
        for (y, z, sd, ln) in rust_sources:
            d = z - P[:, 2]
            t = P[:, 1] - y + 0.02 * np.sin(d * 6.0 + y)
            w = 0.035 + 0.06 * np.clip(d / ln, 0, 1)
            env = np.exp(-(t / w) ** 2) * ss(-0.02, 0.04, d) * (1.0 - ss(ln * 0.55, ln, d))
            th = 0.35 + 1.4 * st((P[:, 1] + y * 0.37) / 2.0, 1.0 - np.clip(d, 0.0, 1.9) / 2.0)
            m = np.maximum(m, env * th * (P[:, 0] * sd > 0))
        return np.clip(m * strength, 0, 1) * side_face
    if rust_sources:
        marks.append((runs, rust))

    def scuff(P, N):
        m = np.zeros(len(P))
        for (y0, y1, z0, z1) in scuffs:
            inside = ss(y0 - 0.6, y0 + 0.6, P[:, 1]) * (1 - ss(y1 - 0.6, y1 + 0.6, P[:, 1])) * ss(z0 - 0.1, z0 + 0.15, P[:, 2]) * (1 - ss(z1 - 0.15, z1 + 0.1, P[:, 2]))
            streaky = np.clip(0.5 + 0.9 * _noise(P * np.array([1, 0.6, 7.0]), 3.0, seed), 0, 1)
            m = np.maximum(m, inside * streaky)
        return np.clip(m * 0.85 * strength, 0, 1) * (np.abs(N[:, 0]) > 0.4)
    if scuffs:
        marks.append((scuff, (0.55, 0.40, 0.30)))

    def slime_fn(P, N):
        z = P[:, 2]
        band = (1.0 - ss(0.05, 0.28 + 0.12 * _noise(P, 1.3, seed), z)) * (z > -0.3)
        bow = 1.0 + 0.8 * np.exp(-(P[:, 1] - H.y0) / 5.0)
        return np.clip(band * 0.75 * bow * strength, 0, 1) * (np.abs(N[:, 2]) < 0.8)
    if waterline:
        marks.append((slime_fn, slime))
    return marks


def apply_marks(objs, marks):
    import story
    for ob in objs:
        for fn, tint in marks:
            story.mark(ob, fn, tint)


# ------------------------------------------------------------------ assembly and export

def finish(objs, name):
    return rs.finish(objs, name)


def part_mesh(objs, name):
    """A moving part's mesh (its pivot at the origin)."""
    return rs.finish(objs, name)


def export(vid, body, parts, entries, anchors, info, notes, age=0.55, mask_size=None, marks=None, dry=False):
    """Bakes occlusion (and the marks) into the vertex colour, exports each part once and the body with its sidecar."""
    import contextlib
    import kit
    import surf
    from ttd import wb
    try:
        from lib import gpulock
        turn = gpulock.turn(label=f"ships {vid}")       # every bake of this export in one GPU turn (one child, one wait)
    except Exception:  # noqa: BLE001
        turn = contextlib.nullcontext()
    with turn:
        return _export(vid, body, parts, entries, anchors, info, notes, age, mask_size, marks, dry, kit, surf, wb)


def _export(vid, body, parts, entries, anchors, info, notes, age, mask_size, marks, dry, kit, surf, wb):
    if marks:
        apply_marks([body], marks)
    kit.weather(body, {k: v for k, v in parts.items()}, [], None, strength=0.5, floor=0.5, samples=24)
    if dry or LOCAL:
        return None
    for mid, ob in parts.items():
        kind = next((e["kind"] for e in entries if e["mesh"] == mid), None)
        wb.export_asset(ob, mid, CATEGORY, ground=False, notes=f"moving part of {vid}; its origin is its pivot",
                        extra={"part_of": vid, "age": age, "surfaces": surf.table([m.name for m in ob.data.materials if m])}, vertex_color="ACTIVE",
                        part_kind=kind or "rotor", wmask_ground_z=None,
                        wmask=False if kind in ("cargo", "sail") else None)       # loads and sails: no weathering mask (one GPU turn less each)
    extra = dict(info)
    extra.setdefault("paint_slot", "m_hull_paint")
    names = [m.name for m in body.data.materials if m]
    for s2 in ("m_hull_paint2", "m_paint_boat_livery2"):      # the company's secondary colour (one slot per sidecar)
        if s2 in names:
            extra.setdefault("paint_slot2", s2)
            extra.setdefault("paint2_default", "#e6dcc4")
    extra.update({"age": age, "surfaces": surf.table([m.name for m in body.data.materials if m]),
                  "material_params": {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1], "metallic": S.MATERIALS[m.name][2]}
                                      for m in body.data.materials if m and m.name in S.MATERIALS}})
    wmask = None
    if mask_size:
        from weather import masks
        try:
            wm = masks.bake(body, vid, os.path.join(wb.export_dir(), CATEGORY), size=mask_size, ground_z=0.0)
            wm.pop("path", None)
            extra["wmask"] = wm
            wmask = False
        except Exception as e:  # noqa: BLE001
            print(f"WMASK {mask_size} FAILED for {vid}: {e}")
    return wb.export_asset(body, vid, CATEGORY, length=info["length"], parts=entries, anchors=anchors, ground=False, notes=notes + NOTE, extra=extra,
                           vertex_color="ACTIVE", wmask=wmask, wmask_ground_z=0.0)


NOTE = (" Ship contract (docs/art/asset-contract.md, 'Ships'): nose at -Y, origin at mid-length on the centre line, z = 0 at the LOADED waterline; "
        "float z = 0 on the water (draught_empty < draught: lift the hull by the difference when empty). Slot m_hull_paint is near-white: tint it per company "
        "(paint_default is the livery the review used). nosnow_hull_under is the antifouling below the waterline. COLOR_0 RGB multiplies base colour "
        "(baked occlusion and the hull's own story: rust runs, scuffs, the waterline slime); A is 0, never opacity. light_port is +X (red), light_starboard -X (green).")


# ------------------------------------------------------------------ small machine shape checks (no GPU, no export)

def local_shot(asset_id, objs, views=("q", "side", "front", "top"), samples=10, res=(1100, 620)):
    out = os.environ.get("SHIPS_LOCAL_OUT", "/tmp")
    os.makedirs(out, exist_ok=True)
    for ob in objs:
        print(f"TRIS {ob.name}: {shapes.tri_count(ob)}")
    if not views or views == [""] or views == ["none"]:
        return
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = samples
    sc.cycles.use_denoising = True
    sc.render.resolution_x, sc.render.resolution_y = res
    sc.view_settings.view_transform = "AgX"
    lo, hi = shapes.bounds(objs)
    c = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, max(0.0, (lo.z + hi.z) / 2)))
    size = max(hi.y - lo.y, hi.x - lo.x, 4.0)
    made = []
    bpy.ops.mesh.primitive_plane_add(size=2000, location=(0, 0, 0.0))
    g = bpy.context.active_object
    m = bpy.data.materials.new("_lw")
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.03, 0.045, 0.04, 1)
    b.inputs["Roughness"].default_value = 0.08
    g.data.materials.append(m)
    made.append(g)
    sd = bpy.data.lights.new("_ls", "SUN")
    sd.energy = 4.0
    sun = bpy.data.objects.new("_ls", sd)
    sc.collection.objects.link(sun)
    sun.rotation_euler = (math.radians(55), 0, math.radians(-110))
    made.append(sun)
    w = bpy.data.worlds.new("_lw")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.5, 0.6, 0.75, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    sc.world = w
    cd = bpy.data.cameras.new("_lc")
    cd.lens = 85
    cd.clip_end = 5000
    cam = bpy.data.objects.new("_lc", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam
    made.append(cam)
    V = {"q": (228.0, 24.0, 1.0), "side": (270.0, 3.0, 1.0), "front": (200.0, 12.0, 0.5), "top": (228.0, 40.0, 1.5), "rear": (40.0, 18.0, 0.55),
         "low": (240.0, 8.0, 0.5), "under": (270.0, -6.0, 1.0)}
    for v in views:
        az, el, k = V[v]
        tgt = Vector(c)
        if v in ("front", "low"):
            tgt = Vector((c.x, lo.y + size * 0.2, c.z))
        if v == "rear":
            tgt = Vector((c.x, hi.y - size * 0.2, c.z))
        if v == "under":
            g.hide_render = True
        dist = size * 2.9 * k
        a, e = math.radians(az), math.radians(el)
        cam.location = tgt + Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))) * dist
        cam.rotation_euler = (tgt - cam.location).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(out, f"{asset_id}_{v}.png")
        try:
            from lib import gpulock          # a short-lived child renders it on the build PC and frees the card (integrator)
            gpulock.render(label=f"ships local {asset_id} {v}")
        except ImportError:
            bpy.ops.render.render(write_still=True)
        g.hide_render = False
        print("LOCAL", sc.render.filepath)
    for o in made:
        bpy.data.objects.remove(o, do_unlink=True)


def slab(zfn, x0, x1, y0, y1, nx, ny, thick, slot, name="slab", part=None, edge_slot=None, under_slot=None):
    """A thin closed slab whose top follows z = zfn(x, y) over a rectangle (cambered roofs, hatch boards, decks)."""
    V, F, FS = [], [], []
    xs = np.linspace(x0, x1, nx + 1)
    ys = np.linspace(y0, y1, ny + 1)
    w = nx + 1
    for top in (True, False):
        for y in ys:
            for x in xs:
                z = zfn(x, y)
                V.append((x, y, z if top else z - thick))
    off = len(xs) * len(ys)
    for j in range(ny):
        for i in range(nx):
            a = j * w + i
            F.append((a, a + 1, a + w + 1, a + w))
            FS.append(slot)
            F.append((off + a, off + a + w, off + a + w + 1, off + a + 1))
            FS.append(under_slot or slot)
    ring = [j * w for j in range(ny + 1)][::-1] + [i for i in range(1, nx + 1)] + [j * w + nx for j in range(1, ny + 1)] + [ny * w + i for i in range(nx - 1, 0, -1)]
    ring = [i for i in range(nx + 1)] + [j * w + nx for j in range(1, ny + 1)] + [ny * w + i for i in range(nx - 1, -1, -1)] + [j * w for j in range(ny - 1, 0, -1)]
    for k in range(len(ring)):
        a, b = ring[k], ring[(k + 1) % len(ring)]
        F.append((a, off + a, off + b, b))
        FS.append(edge_slot or slot)
    ob = rs.mesh(name, V, F, slot, part or name, True, FS)
    rs.recalc(ob)
    rs.sharp(ob, 35.0)
    return ob


def box(x0, x1, y0, y1, z0, z1, slot, chamfer=None, name="box", part=None, lines=None, frame="+Z", grid=1.2):
    """rs.box with a coarser cut grid (rs.box cuts every face on 26 cm, which runs to thousands of faces on a 12 m container
    or a ship's coaming). 1.2 m keeps enough vertices for the baked occlusion and the broad stains; 0 for none."""
    lo = (min(x0, x1), min(y0, y1), min(z0, z1))
    hi = (max(x0, x1), max(y0, y1), max(z0, z1))
    ax = "XYZ".index(frame[1])
    o = [i for i in range(3) if i != ax]
    outline = rs.rect(lo[o[0]], lo[o[1]], hi[o[0]], hi[o[1]])
    at = hi[ax] if frame[0] == "+" else lo[ax]
    return rs.plate(outline, hi[ax] - lo[ax], slot, frame, at, lines, chamfer, name, part, grid=grid)


def tufts(points, h=0.22, seed=1, slot="foliage_weeds", blades=(5, 10), spread=0.05, name="weeds"):
    """Weeds: a tuft of thin blades at each (x, y, z), leaning out at random, both faces (opaque blade geometry, never
    cards). Tufts vary in height and tone; a few are taller stalks. One object; slot foliage_* (not weathered; the engine
    tints it with the season)."""
    rng = np.random.default_rng(seed)
    V, F = [], []
    tone = []
    for (x, y, z) in points:
        hh = h * float(rng.uniform(0.45, 1.5)) * (1.8 if rng.random() < 0.12 else 1.0)
        tn = float(rng.uniform(0.0, 0.3))
        for _ in range(int(rng.integers(blades[0], blades[1] + 1))):
            a = float(rng.uniform(0, 2 * math.pi))
            lean = float(rng.uniform(0.08, 0.45)) * hh
            w = float(rng.uniform(0.008, 0.02))
            bx, by = x + float(rng.uniform(-spread, spread)), y + float(rng.uniform(-spread, spread))
            ht = hh * float(rng.uniform(0.55, 1.0))
            tip = (bx + lean * math.cos(a), by + lean * math.sin(a), z + ht)
            mid = (bx + 0.4 * lean * math.cos(a), by + 0.4 * lean * math.sin(a), z + 0.6 * ht)
            px, py = -math.sin(a) * w, math.cos(a) * w
            i0 = len(V)
            V += [(bx - px, by - py, z - 0.02), (bx + px, by + py, z - 0.02), (mid[0] + px * 0.7, mid[1] + py * 0.7, mid[2]), (mid[0] - px * 0.7, mid[1] - py * 0.7, mid[2]), tip]
            F += [(i0, i0 + 1, i0 + 2, i0 + 3), (i0 + 3, i0 + 2, i0 + 4), (i0 + 3, i0 + 2, i0 + 1, i0), (i0 + 4, i0 + 2, i0 + 3)]
            tone += [tn] * 5
    if not V:
        return None
    ob = rs.mesh(name, V, F, slot, "weeds", False)
    a = ob.data.attributes.get("tone") or ob.data.attributes.new("tone", "FLOAT", "POINT")
    a.data.foreach_set("value", np.array(tone, np.float32))
    ob.data.update()
    return ob


def funnel_band(x, y, z_base, za, zb, a, b, rake, slot, grow=0.006, n=32, name="funnel_band"):
    """A painted band round an elliptical raked funnel (sk.funnel's shape), standing a hair proud of it."""
    tr = math.tan(math.radians(rake))
    V, F = [], []
    for zz in (za, zb):
        for k in range(n):
            t = 2 * math.pi * k / n
            V.append((x + (a + grow) * math.cos(t), y + (b + grow) * math.sin(t) + (zz - z_base) * tr, zz))
    for k in range(n):
        k1 = (k + 1) % n
        F.append((k, k1, n + k1, n + k))
    return rs.mesh(name, V, F, slot, "funnel", True)


# ------------------------------------------------------------------ bulk loads (cargo parts)

def _bnoise(x, y, seed, amp):
    return amp * (math.sin(x * 3.1 + seed) * math.sin(y * 2.3 + seed * 1.7) * 0.5 + 0.3 * math.sin(x * 7.9 - y * 5.3 + seed * 2.9)
                  + 0.2 * math.sin(x * 13.7 + y * 11.1 + seed * 0.7))


def bulk_heap(x0, x1, y0, y1, crest, slot, seed=1.0, name="heap", cones=None, slope=0.62, amp=0.06, base=None, part="load"):
    """A bulk load in an open hold or hatch: the cones each loading chute left (peaks of different heights, flanks at the
    angle of repose) merged over a level fill that reaches the sides; lumpy at two scales. The slab hangs 0.25 m deep."""
    import random
    rnd = random.Random(int(seed * 1000))
    cones = cones or max(1, int(round((y1 - y0) / 4.8)))
    span = (y1 - y0) / cones
    hw = (x1 - x0) / 2
    peaks = [(y0 + span * (k + 0.5) + rnd.uniform(-0.2, 0.2) * span, (x0 + x1) / 2 + rnd.uniform(-0.18, 0.18) * hw, crest + rnd.uniform(-0.3, 0.25)) for k in range(cones)]
    zb = (crest - 1.0) if base is None else base
    e = min(1.2, (y1 - y0) * 0.2)

    def zfn(x, y):
        z = zb
        for (py, px, pz) in peaks:
            z = max(z, pz - slope * math.hypot(y - py, (x - px) * 1.15))
        z -= 0.25 * (1 - float(ss(y0, y0 + e, y))) + 0.25 * float(ss(y1 - e, y1, y))
        return z + _bnoise(x * 1.7, y * 1.3, seed, amp) + 0.45 * amp * math.sin(x * 17.3 + y * 3.1 + seed) * math.sin(y * 14.9 - x * 4.3 + seed * 1.3)
    return slab(zfn, x0, x1, y0, y1, max(8, int((x1 - x0) / 0.13)), max(6, int((y1 - y0) / 0.13)), 0.25, slot, name, part)


# ------------------------------------------------------------------ painted art from an atlas (full-colour GPT-image panels)
# A decal is a flat quad a few millimetres proud of a panel, on its own slot whose material carries the atlas image (embedded
# in the .glb). rs.finish() rewrites every UV in metres, so the atlas UVs are put back afterwards from the decal records:
#   q = sk.decal(origin, u, v, w, h, sk.atlas_rect(ATLAS, "castle_l"), "m_paint_boat_art", tex)   (u: reading direction)
#   body = sk.finish([...], VID); sk.decal_uvs(body)

DECALS = []
ATLAS_SIZE = 2048


def atlas_rect(px):
    """(x, y, w, h) in atlas pixels, top-left origin -> (u0, v0, u1, v1) in UV space."""
    x, y, w, h = px
    S_ = float(ATLAS_SIZE)
    return (x / S_, 1.0 - (y + h) / S_, (x + w) / S_, 1.0 - y / S_)


def art_material(slot, image_file):
    """A material whose base colour is an atlas image (art/blender/ships/tex/<file>), satin like enamel."""
    m = bpy.data.materials.get(slot)
    if m is not None and m.get("art"):
        return m
    m = m or bpy.data.materials.new(slot)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    path = os.path.join(HERE, "tex", image_file)
    im = bpy.data.images.load(path, check_existing=True)
    tx = nt.nodes.new("ShaderNodeTexImage")
    tx.image = im
    nt.links.new(tx.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.42
    bsdf.inputs["Metallic"].default_value = 0.0
    m["art"] = 1
    return m


def decal(origin, u, v, w, h, rect, slot, image_file, name="art", depth=0.01):
    """A w x h quad from `origin` (its lower-left as the viewer reads it) along unit vectors u (right) and v (up); faces u x v."""
    o, u, v = Vector(origin), Vector(u).normalized(), Vector(v).normalized()
    V = [o, o + u * w, o + u * w + v * h, o + v * h]
    ob = rs.mesh(name, [tuple(p) for p in V], [(0, 1, 2, 3)], "m_paint_boat_cream", "art", False)
    ob.data.materials[0] = art_material(slot, image_file)
    DECALS.append(dict(o=o, u=u, v=v, n=u.cross(v).normalized(), w=w, h=h, rect=rect, slot=slot, depth=depth))
    return ob


def decal_uvs(ob):
    """After finish(): the atlas UVs of every face on a decal slot, from the decal records."""
    from lib import compat
    me = ob.data
    slots = {d["slot"] for d in DECALS}
    idx = {i for i, m in enumerate(me.materials) if m and m.name in slots}
    if not idx:
        return 0
    uv, _ = compat.active_uv_data(ob)
    uv = uv.copy()
    done = 0
    for poly in me.polygons:
        if poly.material_index not in idx:
            continue
        c = Vector(poly.center)
        for d in DECALS:
            q = c - d["o"]
            if abs(q.dot(d["n"])) > d.get("depth", 0.01):
                continue
            a, b = q.dot(d["u"]) / d["w"], q.dot(d["v"]) / d["h"]
            if not (-0.01 <= a <= 1.01 and -0.01 <= b <= 1.01):
                continue
            u0, v0, u1, v1 = d["rect"]
            for li in poly.loop_indices:
                p = me.vertices[me.loops[li].vertex_index].co - d["o"]
                aa, bb = p.dot(d["u"]) / d["w"], p.dot(d["v"]) / d["h"]
                uv[li] = (u0 + aa * (u1 - u0), v0 + bb * (v1 - v0))
            done += 1
            break
    compat.set_uv_data(ob, uv)
    print(f"decal_uvs: {done} faces on {sorted(slots)}")
    return done


# ------------------------------------------------------------------ marks traced into geometry (funnel marks, hull names)
# From the 2d GPT-image sheets (art/2d/pass5/ships/<job>/<job>.png, key colours on black): each key colour is one
# layer (white = the mark, red = its second colour, blue = the third), cut from the sheet's item by a crop in fractions,
# all layers trimmed to their common box so they stay registered. The layers become rectangles of geometry (runs per row,
# merged downward), laid on the surface a few millimetres apart.

PASS5 = os.path.join(ART, "..", "2d", "pass5", "ships")
KEYS = {"white": lambda r, g, b: np.minimum(r, np.minimum(g, b)), "red": lambda r, g, b: r - np.maximum(g, b), "blue": lambda r, g, b: b - np.maximum(r, g)}


def mark_layers(job, crop=(0.0, 0.0, 1.0, 1.0), cols=150, layers=("red", "white", "blue"), thr=0.45):
    """{layer: bool mask (row 0 at the top)} for one item of a key-colour sheet, all on one grid."""
    path = os.path.join(PASS5, job, job + ".png")
    im = bpy.data.images.load(path, check_existing=True)
    w, h = im.size
    px = np.empty(w * h * 4, np.float32)
    im.pixels.foreach_get(px)
    a = px.reshape(h, w, 4)[::-1]
    x0, y0, x1, y1 = crop
    a = a[int(y0 * h):int(y1 * h), int(x0 * w):int(x1 * w)]
    hh, ww = a.shape[:2]
    rows = max(1, int(round(cols * hh / ww)))
    ys = ((np.arange(rows) + 0.5) / rows * hh).astype(int)
    xs = ((np.arange(cols) + 0.5) / cols * ww).astype(int)
    s = a[ys[:, None], xs[None, :]]
    r, g, b = s[..., 0], s[..., 1], s[..., 2]
    out = {k: KEYS[k](r, g, b) > thr for k in layers}
    union = np.zeros_like(next(iter(out.values())))
    for m in out.values():
        union |= m
    rr, cc = np.where(union.any(1))[0], np.where(union.any(0))[0]
    if len(rr) == 0:
        return {}
    return {k: m[rr[0]:rr[-1] + 1, cc[0]:cc[-1] + 1] for k, m in out.items() if m.any()}


def _runs(m):
    out, open_ = [], {}
    for r in range(m.shape[0] + 1):
        runs = set()
        if r < m.shape[0]:
            row, c, n = m[r], 0, m.shape[1]
            while c < n:
                if row[c]:
                    c0 = c
                    while c < n and row[c]:
                        c += 1
                    runs.add((c0, c))
                else:
                    c += 1
        nxt = {}
        for run, r0 in open_.items():
            if run in runs:
                nxt[run] = r0
            else:
                out.append((run[0], run[1], r0, r))
        for run in runs:
            if run not in nxt:
                nxt[run] = r
        open_ = nxt
    return out


def traced(mask, where, w, h, slot, name="mark", step=0.06, grow=0.1):
    """Geometry for a mask fitted into w x h (metres, aspect kept, centred): where(s, t) -> (point, normal) maps s across
    (0..w, reading direction) and t up (0..h). Each run is cut every `step` metres so it follows a curved surface."""
    rows, cols = mask.shape
    sc = min(w / cols, h / rows)
    s0, t0 = (w - cols * sc) / 2, (h - rows * sc) / 2
    V, F = [], []
    for (c0, c1, r0, r1) in _runs(mask):
        a0, a1 = s0 + (c0 - grow) * sc, s0 + (c1 + grow) * sc
        b0, b1 = t0 + (rows - r1 - grow) * sc, t0 + (rows - r0 + grow) * sc
        n = max(1, int(math.ceil((a1 - a0) / step)))
        k0 = len(V)
        for i in range(n + 1):
            sa = a0 + (a1 - a0) * i / n
            for tb in (b0, b1):
                V.append(tuple(where(sa, tb)))
        for i in range(n):
            q = k0 + 2 * i
            F.append((q, q + 2, q + 3, q + 1))
    if not F:
        return None
    ob = rs.mesh(name, V, F, slot, "marks", False)
    ob.data.shade_flat()
    return ob


def funnel_mark(job, crop, x, y, zc, a, b, rake, h, side_layers=None, off=0.006, cols=150, z0=0.0):
    """A house mark on both sides of an elliptical funnel (half axes a across, b along, raked by `rake` degrees from z0),
    centred at height zc, h tall. side_layers: {layer: slot} (default red -> the company primary, white -> its secondary,
    blue -> black)."""
    slots = side_layers or {"red": "m_hull_paint", "white": "m_hull_paint2", "blue": "m_ship_black"}
    L = mark_layers(job, crop, cols=cols, layers=tuple(slots))
    tr = math.tan(math.radians(rake))
    out = []
    w = 2.2 * b * 0.55
    for side in (1, -1):
        for k, (layer, slot) in enumerate(slots.items()):
            if layer not in L:
                continue
            d = off * (1 + k)

            def where(s, t, side=side, d=d):
                th = (s - w / 2) / b
                z = zc - h / 2 + t
                px, py = side * (a + d) * math.cos(th), side * (b + d) * math.sin(th)
                return (x + px, y + py + (z - z0) * tr, z)
            ob = traced(L[layer], where, w, h, slot, name="funnel_mark")
            if ob is not None:
                out.append(ob)
    return out


def hull_name(H, job, crop, y_mid, z_mid, w, h, slot="m_hull_paint2", off=0.008, cols=260, layer="white", sides=(1, -1), step=0.15):
    """A hull name (or port) traced onto both sides of the hull, centred at (y_mid, z_mid), reading from bow to stern on
    the right (+X) side as a viewer sees it and mirrored correctly on the left."""
    L = mark_layers(job, crop, cols=cols, layers=(layer,))
    if layer not in L:
        return []
    out = []
    for side in sides:
        def where(s, t, side=side):
            yy = (y_mid - w / 2 + s) if side > 0 else (y_mid + w / 2 - s)     # left to right as the viewer on that side sees it
            z = z_mid - h / 2 + t
            return (side * (H.side_x(yy, z) + off), yy, z)
        ob = traced(L[layer], where, w, h, slot, name="hull_name", step=step)
        if ob is not None:
            out.append(ob)
    return out


# ------------------------------------------------------------------ a wheelhouse with depth (frames, door, rails, roof gear)

def wheelhouse(x0, x1, y0, y1, z0, wall=1.0, glass=0.95, wall_slot="m_ship_white", frame="m_ship_white", roof="m_ship_white", roof_lip=0.18, rake=0.12,
               panes=(4, 3), door_side=1, gear=("light_mast", "horn", "searchlight"), radar=False, name="wh"):
    """A wheelhouse: a solid lower wall with a moulding and a door (handle, step), the glazing above it set 4 cm back between
    real mullions, the front screens raked forward at the top by `rake` metres, a roof that overhangs on all sides with a
    drip rail and a handrail round its edge, and gear on the roof (a light mast with its lantern, a horn, a searchlight,
    optionally a radar scanner on a post). Front faces -Y. Returns its objects."""
    o = []
    zg = z0 + wall
    zt = zg + glass
    # the lower wall, a moulding at sill height
    o.append(box(x0, x1, y0, y1, z0, zg, wall_slot, 0.025, name + "_wall", name, grid=0.6))
    o.append(box(x0 - 0.03, x1 + 0.03, y0 - 0.03, y1 + 0.03, zg - 0.06, zg, frame, 0.01, name + "_sill", name, grid=0))
    # the glazing: a dark core set back, mullions and a head rail proud of it; the front screens raked out at the top
    gx0, gx1, gy0, gy1 = x0 + 0.04, x1 - 0.04, y0 + 0.04, y1 - 0.04
    V = [(gx0, gy0, zg), (gx1, gy0, zg), (gx1, gy1, zg), (gx0, gy1, zg), (gx0, gy0 - rake, zt), (gx1, gy0 - rake, zt), (gx1, gy1, zt), (gx0, gy1, zt)]
    F = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
    o.append(rs.mesh(name + "_glass", V, F, "glass_ship", name, False))
    nf, ns = panes
    for k in range(nf + 1):          # front mullions, following the rake
        x = x0 + (x1 - x0) * k / nf
        o.append(rs.tube([(x, y0 - 0.005, zg), (x, y0 - rake - 0.005, zt)], 0.035, frame, 6, name=name + "_mullion", part=name))
    for side, xs in ((1, x1), (-1, x0)):
        for k in range(ns + 1):
            y = y0 + (y1 - y0) * k / ns
            yt = y - rake * (1 - k / ns)
            o.append(rs.tube([(xs + side * 0.005, y, zg), (xs + side * 0.005, yt, zt)], 0.035, frame, 6, name=name + "_mullion", part=name))
    for k in range(nf + 1):
        x = x0 + (x1 - x0) * k / nf
        o.append(rs.tube([(x, y1 + 0.005, zg), (x, y1 + 0.005, zt)], 0.035, frame, 6, name=name + "_mullion", part=name))
    o.append(rs.tube([(x0, y0 - rake, zt), (x1, y0 - rake, zt), (x1, y1, zt), (x0, y1, zt)], 0.045, frame, 6, name=name + "_head", part=name, closed=True))
    # the door in the side wall: a panel, a handle, a step
    xd = x1 if door_side > 0 else x0
    yd0, yd1 = y1 - 0.95, y1 - 0.2
    o.append(box(xd - 0.03 if door_side > 0 else xd - 0.02, xd + 0.02 if door_side > 0 else xd + 0.03, yd0, yd1, z0 + 0.05, zg - 0.08, frame, 0.008, name + "_door", name, grid=0))
    o.append(rs.revolve([(0, 0), (0.02, 0), (0.025, 0.03), (0, 0.05)], "X",
                        (xd + door_side * 0.02, yd0 + 0.12, z0 + 0.6), 8, "m_brass", name + "_handle", name))
    o.append(box(xd - 0.15 if door_side < 0 else xd, xd if door_side < 0 else xd + 0.15, yd0, yd1, z0 - 0.02, z0 + 0.03, "m_ship_dark", 0.005, name + "_step", name, grid=0))
    # the roof: an overhang with a drip rail, a handrail round it, gear on top
    zr = zt + 0.02
    o.append(box(x0 - roof_lip, x1 + roof_lip, y0 - rake - roof_lip, y1 + roof_lip * 0.6, zr, zr + 0.09, roof, 0.03, name + "_roof", name, grid=0.6))
    o.append(rs.tube([(x0 - roof_lip, y0 - rake - roof_lip, zr + 0.02), (x1 + roof_lip, y0 - rake - roof_lip, zr + 0.02), (x1 + roof_lip, y1 + roof_lip * 0.6, zr + 0.02),
                      (x0 - roof_lip, y1 + roof_lip * 0.6, zr + 0.02)], 0.02, "m_ship_dark", 5, name=name + "_drip", part=name, closed=True))
    zh = zr + 0.09
    pts = [(x0 - roof_lip + 0.08, y0 - rake - roof_lip + 0.08, zh), (x1 + roof_lip - 0.08, y0 - rake - roof_lip + 0.08, zh), (x1 + roof_lip - 0.08, y1 + roof_lip * 0.6 - 0.08, zh),
           (x0 - roof_lip + 0.08, y1 + roof_lip * 0.6 - 0.08, zh)]
    o += rail(pts + [pts[0]], h=0.3, posts=0.7, r=0.014, slot=frame, rows=1, name=name + "_roofrail")
    xc, yc = (x0 + x1) / 2, (y0 + y1) / 2
    if "light_mast" in gear:
        o.append(rs.tube([(xc, y1 - 0.3, zh), (xc, y1 - 0.3, zh + 1.6)], 0.035, frame, 8, name=name + "_lmast", part=name))
        o.append(box(xc - 0.35, xc + 0.35, y1 - 0.33, y1 - 0.27, zh + 1.2, zh + 1.25, frame, 0.005, name + "_lyard", name, grid=0))
        for dx in (-0.3, 0.3):
            o.append(rs.revolve([(0, 0), (0.05, 0), (0.05, 0.12), (0, 0.14)], "Z", (xc + dx, y1 - 0.3, zh + 1.25), 8, "emit_nav_white", name + "_lantern", name))
    if "horn" in gear:
        o.append(rs.revolve([(0.0, 0.0), (0.05, 0.0), (0.06, 0.25), (0.12, 0.38), (0.0, 0.38)], "Y", (x0 + 0.3, y0 + 0.2, zh + 0.1), 10, "m_brass", name + "_horn", name))
    if "searchlight" in gear:
        o.append(rs.revolve([(0, 0), (0.12, 0), (0.14, 0.18), (0, 0.2)], "Y", (x1 - 0.35, y0 + 0.1, zh + 0.18), 12, "m_ship_dark", name + "_search", name))
        o.append(box(x1 - 0.4, x1 - 0.3, y0 + 0.15, y0 + 0.25, zh, zh + 0.12, "m_ship_dark", 0.005, name + "_search_post", name, grid=0))
    if radar:
        o.append(box(xc - 0.07, xc + 0.07, yc - 0.07, yc + 0.07, zh, zh + 0.7, frame, 0.005, name + "_radar_post", name, grid=0))
        o.append(box(xc - 0.8, xc + 0.8, yc - 0.06, yc + 0.06, zh + 0.7, zh + 0.82, "m_ship_dark", 0.01, name + "_radar", name, grid=0))
    return o


def flat_mark(job, crop, x_face, y_mid, z_mid, w, h, slot="m_hull_paint2", off=0.008, cols=260, layer="white", sides=(1, -1), name="mark"):
    """A traced mark on the flat side faces x = +-x_face (a coaming, a casing, a wall), centred at (y_mid, z_mid), reading
    left to right from each side."""
    L = mark_layers(job, crop, cols=cols, layers=(layer,))
    if layer not in L:
        return []
    out = []
    for side in sides:
        def where(s, t, side=side):
            yy = (y_mid - w / 2 + s) if side > 0 else (y_mid + w / 2 - s)
            return (side * (x_face + off), yy, z_mid - h / 2 + t)
        ob = traced(L[layer], where, w, h, slot, name=name, step=0.5)
        if ob is not None:
            out.append(ob)
    return out


def plank_bundle(x0, x1, y0, y1, z0, h, rng, name="bundle", tarp=False):
    """A bundle of sawn boards as it is really stacked: layers of boards with ragged, staggered ends, each layer its own shade,
    the bundle one of three woods (fresh yellow-white, weathered grey, redwood), strapped twice; under a green tarpaulin if
    `tarp`. Returns its objects."""
    o = []
    wood = ["m_load_planks", "m_load_planks", "m_load_planks_grey", "m_load_planks_red"][int(rng.integers(0, 4))]
    n = max(3, int(h / 0.075))
    th = h / n
    for k in range(n):
        za = z0 + k * th
        ea, eb = float(rng.uniform(-0.18, 0.05)), float(rng.uniform(-0.05, 0.18))
        nb = max(2, int((x1 - x0) / 0.2))
        bw = (x1 - x0) / nb
        if k % 2 == 0:       # every other layer as separate boards, so the ends read as boards
            for b in range(nb):
                d0, d1 = float(rng.uniform(-0.12, 0.06)), float(rng.uniform(-0.06, 0.12))
                bx = box(x0 + b * bw + 0.004, x0 + (b + 1) * bw - 0.004, y0 + ea + d0, y1 + eb + d1, za, za + th - 0.004, wood, 0.0, name, "load", grid=0)
                rs.set_tone(bx, float(rng.uniform(0.0, 0.18)))
                o.append(bx)
        else:
            bx = box(x0, x1, y0 + ea, y1 + eb, za, za + th - 0.004, wood, 0.0, name, "load", grid=0)
            rs.set_tone(bx, float(rng.uniform(0.02, 0.2)))
            o.append(bx)
    for yb in (y0 + 0.5, y1 - 0.5):
        o.append(box(x0 - 0.006, x1 + 0.006, yb, yb + 0.035, z0 - 0.004, z0 + h + 0.006, "m_ship_black", 0.002, "strap", "load", grid=0))
    if tarp:
        o += tarp_load(x0 - 0.05, x1 + 0.05, y0 - 0.1, y1 + 0.1, z0 + h - 0.05, 0.12, slot="m_timber_tar_tarp", name="load_tarp", ropes=3,
                       rope_slot="m_rope", sag=0.02, seed=int(rng.integers(0, 99)))
    return o
