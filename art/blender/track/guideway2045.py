"""The 2045 guideway of the Swift class (docs/art/eras.md 7.6): a slender white concrete beam 2.8 m wide and 1.8 m deep with a
soft rounded underside and a fine dark slot on top, on single tapering oval pylons 32 m apart whose curved heads cup the beam.

  guideway_2045_beam_16m    the beam along Y, origin at mid length on the running surface; ends at +-8.0 exactly, one seamless
                            line (continuous girders: no joint shows); a ring every 0.25 m, so it bends along long curves
  guideway_2045_pylon       origin on the running surface on its axis; the shaft runs to z = -20 and is buried as needed;
                            one every 32 m (every other beam end)
  guideway_2045_pylon_foot  a low oval plinth on the ground round the shaft (origin on the ground on the axis)

The Swift (art/blender/rolling/eras_maglev.py, final 0c33709) is built to the guideway contract's car envelope (asset-contract.md,
"The guideway's section"): its skirts hang beside the deck to z = -0.92 outside |x| 1.50 and its levitation magnets reach under the
deck's edge (|x| 0.95 .. 1.40, z -0.62 .. -0.90). So this beam has the same deck (2.80 wide, 0.40 deep) and below it a slender keel
no wider than |x| 0.84 down to z = -1.0, ending in the soft rounded belly at z = -1.8; the pylon's cradle cups the belly below -1.0.

  tools/buildpc/bl.sh track art/blender/track/guideway2045.py --only=export,review
"""
import glob
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))

import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import guideway as gw  # noqa: E402
import kit  # noqa: E402
import lib  # noqa: E402
from lib import img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = kit.ARGS
SAMPLES = int(ARGS.get("samples", 48))
WHITE = "m_stone_concrete_white"      # sides, underside, pylons: ashlar class (streaks, lichen on the north faces)
DECK = "m_concrete_deck_white"        # the running surface: matte
SLOT = "nosnow_dark_slot"             # the slot on top: not weathered
HW = 1.40                             # half width of the deck
DECK_D = 0.40                         # the deck's depth at its edge
KW = 0.84                             # half width of the keel (the car's magnets run outside |x| 0.88 below the deck)
Z_SIDE = -1.0                         # where the keel's straight sides turn into the rounded belly
DEPTH = 1.80
P = 2.4                               # the belly's superellipse power: soft, not a semicircle
AGE = 0.3


def log(msg):
    print("G45:", msg)
    sys.stdout.flush()


def textures():
    """guideway_white: the station's concrete photograph lifted to a warm white concrete (a map derived from that image)."""
    names = [os.path.join(kit.WORK, f"guideway_white_{s}.png") for s in ("bc", "n", "orm")]
    if "retex" not in ARGS and all(os.path.exists(n) for n in names):
        return
    rgb = img.load(os.path.join(lib.ROOT, gw.SRC["concrete"]))[..., :3].astype(np.float32)
    a, nrm, r, h, _ = kit.tex.process_swatch(rgb, gw.CT, 1024, normal=0.22, rough=(0.74, -0.05, 0.03), delight_radius=0.3)
    lin = img.to_lin(np.clip(a, 0, 1))
    y = img.luma(lin)[..., None]
    m = float(y.mean())
    white = (0.62 + (y - m) * 0.55) * np.array((1.0, 0.985, 0.95), np.float32)
    img.save(names[0], img.to_srgb(np.clip(white, 0, 1)))
    img.save(names[1], nrm)
    img.save(names[2], np.stack([kit._cavity_ao(h, 0.5, 0.8), r, np.zeros_like(r)], -1))


def materials():
    textures()
    kit._material(WHITE, "guideway_white", 0.75)
    kit._material(DECK, "guideway_white", 0.75)
    kit._plain(SLOT, (0.025, 0.025, 0.028), 0.6)


def under_x(z):
    """Half width of the keel at height z below Z_SIDE: a superellipse down to the soffit's middle."""
    t = np.clip((Z_SIDE - z) / (DEPTH + Z_SIDE), 0.0, 1.0)
    return KW * (1.0 - t ** P) ** (1.0 / P)


def section():
    """The ring from the soffit's middle round to the top's middle and back (x, z), starting under the beam."""
    right = []
    zs = np.linspace(-DEPTH, Z_SIDE, 13)
    for z in zs:
        right.append((float(under_x(z)) if z > -DEPTH + 1e-6 else 0.0, float(z)))
    right[0] = (0.0, -DEPTH)
    right += [(KW, -0.80), (KW, -0.60), (KW, -0.48), (KW + 0.03, -0.425), (KW + 0.11, -DECK_D), (1.15, -DECK_D), (HW - 0.04, -DECK_D), (HW, -DECK_D + 0.04),
              (HW, -0.15), (HW, -0.03), (HW - 0.03, 0.0), (0.9, 0.0), (0.4, 0.0), (0.03, 0.0), (0.03, -0.03), (0.0, -0.03)]
    left = [(-x, z) for (x, z) in reversed(right[1:-1])]
    return right + left


def build_beam(L=16.0, seed=4):
    K = gw.Parts(seed)
    sec = np.array(section())
    n = int(round(L / 0.25)) + 1
    ys = np.linspace(-L / 2, L / 2, n)
    R = np.zeros((n, len(sec), 3))
    R[:, :, 0] = sec[:, 0]
    R[:, :, 2] = sec[:, 1]
    R[:, :, 1] = ys[:, None]
    ob = gw.skin(R, "beam", v=ys - ys[0], swap=True, scale=1.0 / gw.CT, off=(0.2, 0.41), smooth=40.0)
    me = ob.data
    me.materials.clear()
    for s in (WHITE, DECK, SLOT):
        me.materials.append(bpy.data.materials[s])
    Pv = R.reshape(-1, 3)
    idx = []
    for p in me.polygons:
        zs = [Pv[v][2] for v in p.vertices]
        xs = [abs(Pv[v][0]) for v in p.vertices]
        if max(xs) < 0.031 and min(zs) > -0.031:
            idx.append(2)
        elif min(zs) > -0.001:
            idx.append(1)
        else:
            idx.append(0)
    me.polygons.foreach_set("material_index", np.array(idx, np.int32))
    # what twenty years do to white concrete: rain runs down the flanks from the top edge, grey-brown under the belly,
    # dust along the deck's edges; nothing near the ends, so every length meets the next without a seam
    x, y, z = Pv[:, 0], Pv[:, 1], Pv[:, 2]
    t = np.ones((len(Pv), 3)) * np.array((0.98, 0.975, 0.95))
    ends = np.clip((L / 2 - np.abs(y)) / 0.8, 0.0, 1.0)
    rs = np.random.RandomState(seed)
    run = 1.0 - (0.14 * gw.vnoise(y, 0.35, seed + 1, 3) + 0.22 * np.clip(gw.vnoise(y, 0.8, seed + 2, 1) - 0.62, 0.0, 1.0) / 0.38) * ends
    flank = (z < -0.02) & (z > -1.75)
    t[flank] *= (run[flank] ** np.interp(z[flank], [-1.75, -1.2, -0.45, -0.38, -0.02], [0.4, 1.0, 1.3, 1.1, 0.6]))[:, None]
    under = (z < -0.39) & (z > -0.41)
    gw.stain(t, under, (0.80, 0.79, 0.75), np.ones(int(under.sum())) * 0.6)                 # the deck's underside in its own shade
    belly = z < -1.3
    gw.stain(t, belly, (0.80, 0.76, 0.70), np.clip((-1.3 - z[belly]) / 0.5, 0.0, 1.0) * (0.6 + 0.4 * gw.vnoise(y[belly], 1.4, seed + 3)) * (0.5 + 0.5 * ends[belly]))
    top = z > -0.001
    gw.stain(t, top, (0.86, 0.85, 0.82), np.clip((np.abs(x[top]) - 0.9) / 0.5, 0.0, 1.0) * 0.8)
    kit.tint_array(ob, np.clip(t, 0, 1))
    K.add(ob)
    out = kit.finish(K.parts, "guideway_2045_beam_16m", ao=True, samples=24, strength=0.85, floor=0.5, ground=False)
    Pm = shapes.verts_of(out)
    bad = envelope_hits(Pm) + int((Pm[:, 2] > 0.001).sum())
    log(f"beam: x {Pm[:, 0].min():.3f}..{Pm[:, 0].max():.3f}, z {Pm[:, 2].min():.3f}..{Pm[:, 2].max():.3f}, vertices where the Swift's skirt runs: {bad}; tris {shapes.tri_count(out)}")
    return out


def envelope_hits(Pm):
    """Vertices where the contract lets the car be: beside the deck |x| >= 1.46 down to z = -1.00, under its edge |x| 0.90 .. 1.46
    between z = -0.60 and -1.00, and above the running surface."""
    x, z = np.abs(Pm[:, 0]), Pm[:, 2]
    return int(((x >= 1.46) & (z > -1.0)).sum() + ((x > 0.90) & (x < 1.46) & (z < -0.60) & (z > -1.0)).sum() + (z > 0.02).sum())


def oval(a, b, z, n=32, p=2.2):
    out = []
    for k in range(n):
        th = 2 * math.pi * k / n
        c, s = math.cos(th), math.sin(th)
        out.append((a * math.copysign(abs(c) ** (2 / p), c), b * math.copysign(abs(s) ** (2 / p), s), z))
    return out


def build_pylon(seed=6):
    K = gw.Parts(seed)
    top = -DEPTH - 0.006
    # the shaft: oval, 1.2 m across the line at the head to 2.0 m at the foot (taken at 20 m down); a tulip flare under the head
    rings, zs = [], []
    for z in list(np.linspace(-20.0, -3.2, 22)) + list(np.linspace(-3.0, top, 10)):
        f = np.clip((z + 3.2) / (top + 3.2), 0.0, 1.0)
        flare = f ** 2.2
        a = 0.6 + 0.4 * (-3.2 - min(z, -3.2)) / 16.8 + 0.62 * flare
        b = 0.42 + 0.22 * (-3.2 - min(z, -3.2)) / 16.8 + 0.36 * flare
        rings.append(oval(a, b, float(z)))
        zs.append(float(z))
    R = np.array(rings)
    U = np.concatenate([np.zeros((len(R), 1)), np.cumsum(np.linalg.norm(np.roll(R, -1, 1) - R, axis=2), 1)], 1)
    shaft = gw.skin(R, "shaft", u=U, v=[-z for z in zs], scale=1.0 / gw.CT, off=(0.31, 0.07), smooth=60.0, mat=WHITE)
    Pv = R.reshape(-1, 3)
    t = np.ones((len(Pv), 3)) * np.array((0.97, 0.965, 0.94))
    col = 1.0 - 0.10 * np.random.RandomState(seed).rand(32) ** 1.5
    t *= np.tile(col, len(R))[:, None]
    # dark runs from the cradle down the faces across the line (+-X), fading toward the ground
    ang = np.arctan2(Pv[:, 1], Pv[:, 0])
    for c in (0.0, math.pi):
        w = np.clip(1.0 - np.abs(np.angle(np.exp(1j * (ang - c)))) / 0.5, 0.0, 1.0) * np.interp(Pv[:, 2], [-20, -9, -3, top], [0.2, 0.35, 0.8, 0.6])
        gw.stain(t, np.ones(len(Pv), bool), (0.72, 0.72, 0.68), w)
    kit.tint_array(shaft, np.clip(t, 0, 1))
    K.add(shaft)
    K.add(gw.cap(R[-1], "top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.8, 0.8, 0.78))
    # the cradle: two curved arms that rise from the head round the beam's belly, 0.28 m thick, 1.6 m along the line
    for sx in (-1, 1):
        zz = np.linspace(-1.78, -1.06, 13)
        pts = [(sx * (float(under_x(z)) + 0.012), float(z)) for z in zz]
        rings = []
        for i, (px, pz) in enumerate(pts):
            j0, j1 = max(i - 1, 0), min(i + 1, len(pts) - 1)
            tx, tz = pts[j1][0] - pts[j0][0], pts[j1][1] - pts[j0][1]
            ln = math.hypot(tx, tz)
            nx, nz = tz / ln, -tx / ln
            if nx * px + nz * (pz + 0.9) < 0:                     # away from the beam's middle
                nx, nz = -nx, -nz
            th = 0.28 * (1.0 - 0.45 * i / len(pts))
            half = 0.8 - 0.25 * (i / len(pts)) ** 2
            q0, q1 = (px, pz), (px + nx * th, pz + nz * th)
            rings.append([(q0[0], -half, q0[1]), (q1[0], -half, q1[1]), (q1[0], half, q1[1]), (q0[0], half, q0[1])])
        arm = gw.skin(np.array(rings), "arm", scale=1.0 / gw.CT, smooth=50.0, mat=WHITE)
        K.add(arm, (0.95, 0.94, 0.91))
        K.add(gw.cap(rings[-1], "arm_end", (sx, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.85, 0.84, 0.8))
    occ = [kit.block((2.8, 15.9, 1.8), (0, sy * 8.0, -0.9), chamfer=0.02) for sy in (-1, 1)]
    ob = gw.finish(K, "guideway_2045_pylon", ground=False, occluders=occ)
    Pm = shapes.verts_of(ob)
    bad = envelope_hits(Pm)
    log(f"pylon: top of the cradle z {Pm[:, 2].max():.3f}, x {Pm[:, 0].min():.2f}..{Pm[:, 0].max():.2f}; vertices where the Swift's skirt runs: {bad}; tris {shapes.tri_count(ob)}")
    return ob


def build_foot(seed=8):
    K = gw.Parts(seed)
    rings = [oval(1.25, 0.9, z, 40) for z in (-0.3, 0.05, 0.08)] + [oval(1.15, 0.8, 0.10, 40)]
    ob = gw.skin(np.array(rings), "plinth", scale=1.0 / gw.CT, smooth=50.0, mat=WHITE)
    t = np.ones((len(rings) * 40, 3)) * np.array((0.82, 0.82, 0.76))
    kit.tint_array(ob, t)
    K.add(ob)
    K.add(gw.cap(rings[-1], "plinth_top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.78, 0.8, 0.72))
    return gw.finish(K, "guideway_2045_pylon_foot", ground=True)


def export_all():
    lib.reset()
    gw.gw_materials()
    materials()
    made = []
    sec = {"deck_width": 2.80, "deck_edge_depth": DECK_D, "keel_half_width": KW, "depth": DEPTH, "belly_from_z": Z_SIDE, "underside": "superellipse power 2.4",
           "slot_width": 0.06, "joint": 0.0, "ring_every_m": 0.25, "car_envelope": "as guideway_beam_16m (asset-contract.md, The guideway's section)"}
    for aid, fn, ground, extra, notes in (
            ("guideway_2045_beam_16m", build_beam, False, {"beam_length": 16.0, "section": sec, "pylon_spacing": 32.0},
             "Swift guideway beam (2045): white concrete; the deck 2.8 m wide and 0.40 deep as the guideway contract's section, a slender keel (|x| <= 0.84) with a soft rounded belly to 1.8 m, a fine dark slot on top. Along Y, origin at mid length on the running "
             "surface, ends at +-8.0 exactly: lengths join without a joint. Pylons every 32 m, under every other beam end. Bends along curves of 1,000 m radius and more."),
            ("guideway_2045_pylon", build_pylon, False, {"spacing": 32.0, "shaft": {"head_x": 1.2, "foot_x": 2.0, "bottom_z": -20.0}},
             "Swift guideway pylon (2045): origin on the running surface on its axis; a single tapering oval shaft (1.2 m across at the head, 2.0 m at 20 m down) with a "
             "flared head whose two curved arms cup the beam's belly up to z = -1.06 (below the car's envelope). Buried at the ground."),
            ("guideway_2045_pylon_foot", build_foot, True, {}, "A low oval plinth round the 2045 pylon at the ground; origin on the ground on the pylon's axis.")):
        ob = fn()
        e = {"era": 2045, "age": AGE, "texture_sets": ["guideway_white"]}
        e.update(extra)
        kw = {} if ground else {"wmask_ground_z": None}
        side = wb.export_asset(ob, aid, "track", vertex_color="ACTIVE", ground=ground, notes=notes, extra=e, strict=False, **kw)
        made.append((aid, side["tris"], side["problems"]))
        shapes.remove(ob)
    log("EXPORT DONE: " + "; ".join(f"{a} {t} {p or ''}" for a, t, p in made))


def review():
    from weather import assets, preview
    sys.path.append(os.path.join(HERE, "..", "flora"))
    import scene as flora_scene
    lib.reset()
    root = wb.export_dir()
    cache, placed = {}, []

    def load(aid, cat="track"):
        if aid not in cache:
            with open(os.path.join(root, cat, aid + ".json")) as f:
                side = json.load(f)
            ob = assets.import_glb(os.path.join(root, cat, aid + ".glb"), aid)
            if "wmask" in side:
                side["wmask"]["path"] = os.path.join(root, cat, side["wmask"]["file"])
                i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
                if 0 <= i < len(ob.data.uv_layers):
                    ob.data.uv_layers[i].name = "wmask"
            ob.hide_render = ob.hide_viewport = True
            cache[aid] = (ob, side)
        return cache[aid]

    H = 9.0
    R = 1400.0                                                  # a long smooth curve

    def frame(s):
        th = s / R
        return Matrix.Translation(Vector((R * (1 - math.cos(th)), R * math.sin(th), H))) @ Matrix.Rotation(-th, 4, "Z")

    src, side_b = load("guideway_2045_beam_16m")
    P0 = shapes.verts_of(src)
    Pb = P0.copy()                                              # bent once about its own middle, then laid along the arc
    th = P0[:, 1] / R
    Pb[:, 0] = R - (R - P0[:, 0]) * np.cos(th)
    Pb[:, 1] = (R - P0[:, 0]) * np.sin(th)
    bent = shapes.duplicate(src, "beam_bent")
    shapes.set_verts(bent, Pb)
    for k in range(-5, 6):
        d = shapes.duplicate(bent, f"beam_{k}")
        d.hide_render = d.hide_viewport = False
        d.matrix_world = frame(16.0 * k)
        placed.append((d, side_b, -H))
    for k in range(-2, 3):
        s = 32.0 * k + 8.0
        ob, sd = load("guideway_2045_pylon")
        d = shapes.duplicate(ob, f"pylon_{k}")
        d.hide_render = d.hide_viewport = False
        d.matrix_world = frame(s)
        placed.append((d, sd, -H))
        ob, sf = load("guideway_2045_pylon_foot")
        f = shapes.duplicate(ob, f"foot_{k}")
        f.hide_render = f.hide_viewport = False
        f.matrix_world = Matrix.Translation(frame(s).translation - Vector((0, 0, H + 0.02))) @ Matrix.Rotation(-s / R, 4, "Z")
        placed.append((f, sf, None))
    train = []
    if os.path.exists(os.path.join(root, "rolling", "maglev_2045_lead_a.glb")) and "notrain" not in ARGS:
        s = -30.0
        for aid in ("maglev_2045_lead_a", "maglev_2045_mid_a", "maglev_2045_mid_a", "maglev_2045_lead_a_rear"):
            if not os.path.exists(os.path.join(root, "rolling", aid + ".glb")):
                continue
            with open(os.path.join(root, "rolling", aid + ".json")) as fh:
                Lc = float(json.load(fh).get("length") or 26.0)
            M = frame(s + Lc / 2)
            for ob, sd, kind in assets.assemble(aid, at=tuple(M.translation), rot_z=math.degrees(M.to_euler().z), weathered=False):
                train.append(ob)
            s += Lc + 0.3
        log(f"train: {len(train)} meshes of the Swift")
    g = flora_scene.ground(size=260.0, step=1.0, seed=5, bare=[(frame(32.0 * k + 8.0).translation.x, frame(32.0 * k + 8.0).translation.y, 2.5) for k in range(-2, 3)])
    V = shapes.verts_of(g)
    V[:, 2] = V[:, 2] * 0.3 - 0.02
    shapes.set_verts(g, V)
    bpy.context.view_layer.update()
    for c, sd, gz in placed:
        try:
            preview.apply(c, age=float(sd.get("age", AGE)), damp=0.3, soot=0.05, category="track", mask=(sd.get("wmask") or {}).get("path"), world=True, ground=gz)
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {c.name}: {e!r}")
    everything = [c for c, _, _ in placed] + train + [g]
    GAME = dict(sun_az=292.0, sun_el=24.0)
    tgt = frame(8.0).translation
    frames = [("g45_1_far", "far", tgt - Vector((0, 0, 4.0)), 225.0), ("g45_2_mid", "mid", tgt - Vector((0, 0, 3.0)), 225.0),
              ("g45_3_head", (26.0, 85.0, 2.8, 10.0), tgt - Vector((0, 0, 1.6)), 250.0), ("g45_4_low", (40.0, 35.0, 5.6, 2.0), tgt - Vector((0, 0, 4.0)), 200.0)]
    for name, shot, t_, az in frames:
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=t_, figure=False, ground=False, look="None", samples=SAMPLES, **GAME)
            log("rendered " + name)
        except Exception as e:  # noqa: BLE001
            log(f"FAILED {name}: {e!r}")
    log("REVIEW DONE")


def main():
    only = ARGS.get("only", "export").split(",")
    if "export" in only:
        export_all()
    if "review" in only:
        review()


if __name__ == "__main__":
    main()
