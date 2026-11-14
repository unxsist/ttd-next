"""Two more pylons for the Swift guideway (guideway2045.py), for the core's guideway over houses and along its own railway
(docs/core/api.md 8.1 and 17.8): running surfaces up to 30 m above the ground, and pylons at the lineside of the company's
own straight track (foot 3.4 m beside the track's centre line).

  guideway_2045_pylon_tall            the kit pylon's head and cradle on a shaft that runs on down to z = -32, tapering all the
                                      way (1.2 m across the line at the head, 2.4 m at 32 m down). Placed by its top and buried
                                      at the ground like the kit pylon: no stretching. A taller pylon shows more of the shaft, so
                                      its foot is wider: 1.8 m at 15 m up, 2.2 m at 28 m.
  guideway_2045_pylon_tall_foot       a plinth for it (origin on the ground on the axis), wide enough for any height
  guideway_2045_pylon_lineside        a cantilever: an oval shaft standing 3.4 m to the +X side of the beam's axis, rising to an
                                      arm that sweeps over under the beam and ends in the kit's cradle. Origin on the running
                                      surface over the beam's axis (where the engine's GuidePylon `top` is); turn it 180 degrees
                                      for a foot on the -X side. Its shaft is buried at the ground too (down to z = -32).
  guideway_2045_pylon_lineside_foot   its plinth, origin on the ground at the foot (x = 3.4 in the pylon's frame)

  tools/buildpc/bl.sh track art/blender/track/guideway2045_tall.py --only=export,review
"""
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
import guideway2045 as g45  # noqa: E402
import kit  # noqa: E402
import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

ARGS = kit.ARGS
SAMPLES = int(ARGS.get("samples", 48))
WHITE = g45.WHITE
BOTTOM = -32.0                     # every shaft runs down to here: 30 m running height plus 2 m buried
FOOT_X = 3.4                       # the lineside pylon's foot from the beam's axis (kGuideVergeM)
ARM_Z = -2.05                      # the cantilever arm's centre line under the beam
ARM_HALF = 0.27                    # its half depth where it carries the cradle: its underside at ARM_Z - ARM_HALF
AGE = 0.35


def log(msg):
    print("G45T:", msg)
    sys.stdout.flush()
    try:
        with open(wb.out("g45t_progress.txt"), "a") as f:
            f.write(msg + "\n")
    except Exception:  # noqa: BLE001
        pass


def weather(P, seed, axis_x=0.0, top=-1.8):
    """Twenty years on white concrete: column streaks, dark runs from the head down the faces across the line, darker toward
    the deep (buried) part so whatever shows near the ground is a shade dirtier; the engine adds splash and algae at the ground."""
    rs = np.random.RandomState(seed)
    t = np.ones((len(P), 3)) * np.array((0.96, 0.955, 0.93))
    ang = np.arctan2(P[:, 1], P[:, 0] - axis_x)
    col = 1.0 - 0.12 * gw.vnoise(ang * 6.0, 1.0, seed, 3) - 0.18 * np.clip(gw.vnoise(ang * 3.0, 1.0, seed + 5, 1) - 0.65, 0.0, 1.0) / 0.35
    t *= col[:, None]
    for c in (0.0, math.pi):
        w = np.clip(1.0 - np.abs(np.angle(np.exp(1j * (ang - c)))) / 0.45, 0.0, 1.0) * np.interp(P[:, 2], [BOTTOM, -14, -4, top], [0.35, 0.3, 0.75, 0.6])
        gw.stain(t, np.ones(len(P), bool), (0.70, 0.70, 0.66), w)
    gw.stain(t, np.ones(len(P), bool), (0.86, 0.84, 0.78), np.clip((-6.0 - P[:, 2]) / 20.0, 0.0, 1.0) * 0.6)
    return np.clip(t, 0, 1)


def head_rings(top):
    """The kit pylon's tulip flare under the cradle, from z = -3.2 up to the head (as guideway2045.build_pylon)."""
    out = []
    for z in np.linspace(-3.0, top, 10):
        f = np.clip((z + 3.2) / (top + 3.2), 0.0, 1.0)
        flare = f ** 2.2
        out.append((float(z), 0.6 + 0.62 * flare, 0.42 + 0.36 * flare))
    return out


def cradle(K, x0=0.0, half=0.8):
    """The kit's two curved arms that cup the beam's belly (to z = -1.06, below the car's envelope)."""
    for sx in (-1, 1):
        zz = np.linspace(-1.78, -1.06, 13)
        pts = [(x0 + sx * (float(g45.under_x(z)) + 0.012), float(z)) for z in zz]
        rings = []
        for i, (px, pz) in enumerate(pts):
            j0, j1 = max(i - 1, 0), min(i + 1, len(pts) - 1)
            tx, tz = pts[j1][0] - pts[j0][0], pts[j1][1] - pts[j0][1]
            ln = math.hypot(tx, tz)
            nx, nz = tz / ln, -tx / ln
            if nx * (px - x0) + nz * (pz + 0.9) < 0:
                nx, nz = -nx, -nz
            th = 0.28 * (1.0 - 0.45 * i / len(pts))
            hf = half - 0.25 * (i / len(pts)) ** 2
            q1 = (px + nx * th, pz + nz * th)
            rings.append([(px, -hf, pz), (q1[0], -hf, q1[1]), (q1[0], hf, q1[1]), (px, hf, pz)])
        arm = gw.skin(np.array(rings), "cradle", scale=1.0 / gw.CT, smooth=50.0, mat=WHITE)
        K.add(arm, (0.93, 0.92, 0.88))
        K.add(gw.cap(rings[-1], "cradle_end", (sx, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.85, 0.84, 0.8))


def shaft_mesh(levels, x0, seed, name):
    """An oval shaft through levels [(z, half across the line, half along it)], centred on x = x0."""
    R = np.array([[(x0 + x, y, z) for (x, y, _) in g45.oval(a, b, z)] for (z, a, b) in levels])
    U = np.concatenate([np.zeros((len(R), 1)), np.cumsum(np.linalg.norm(np.roll(R, -1, 1) - R, axis=2), 1)], 1)
    ob = gw.skin(R, name, u=U, v=[-l[0] for l in levels], scale=1.0 / gw.CT, off=(0.31, 0.07), smooth=60.0, mat=WHITE)
    kit.tint_array(ob, weather(R.reshape(-1, 3), seed, x0))
    return ob, R


def build_tall(seed=16):
    K = gw.Parts(seed)
    top = -g45.DEPTH - 0.006
    levels = []
    for z in np.linspace(BOTTOM, -3.2, 30):                     # a ring about every metre: tapering all the way down
        k = (-3.2 - z) / (-3.2 - BOTTOM)
        levels.append((float(z), 0.6 + 0.6 * k, 0.42 + 0.38 * k))
    levels += head_rings(top)
    ob, R = shaft_mesh(levels, 0.0, seed, "shaft")
    K.add(ob)
    K.add(gw.cap(R[-1], "top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.8, 0.8, 0.78))
    cradle(K)
    occ = [kit.block((2.8, 15.9, 1.8), (0, sy * 8.0, -0.9), chamfer=0.02) for sy in (-1, 1)]
    ob = gw.finish(K, "guideway_2045_pylon_tall", ground=False, occluders=occ)
    P = shapes.verts_of(ob)
    log(f"tall: z {P[:, 2].min():.1f}..{P[:, 2].max():.3f}, width across at 15 m down {2 * (0.6 + 0.6 * (15 - 3.2) / 28.8):.2f}, at 28 m {2 * (0.6 + 0.6 * (28 - 3.2) / 28.8):.2f}; "
        f"vertices in the car's envelope {g45.envelope_hits(P)}; tris {shapes.tri_count(ob)}")
    return ob


def build_lineside(seed=18):
    """The cantilever: an oval shaft at x = FOOT_X (across-line half 0.48 at the top to 0.80 at 32 m down, so a 28 m one keeps
    clear of a ballast shoulder at x = 2.30) rising to a haunched bracket. The bracket's top is level just under the beam's belly;
    its underside is flat over the track (|x| < 1.5, 2.32 m below the running surface, clear of the wires) and sweeps down in a
    deep fillet into the shaft, as a real cantilever's bracket does. It carries the kit's cradle over the beam's axis."""
    K = gw.Parts(seed)
    z_top = ARM_Z + ARM_HALF                                     # -1.78: just under the belly
    z_low = ARM_Z - ARM_HALF                                     # -2.32: the underside over the track
    levels = []
    for z in np.linspace(BOTTOM, z_top - 0.05, 32):
        k = (z_top - z) / (z_top - BOTTOM)
        levels.append((float(z), 0.48 + 0.32 * k, 0.50 + 0.25 * k))
    ob, R = shaft_mesh(levels, FOOT_X, seed, "shaft")
    K.add(ob)
    x_face = FOOT_X - 0.40                                       # where the fillet meets the shaft
    x_f0 = 1.5                                                   # where the fillet starts
    drop = 1.6                                                   # how far it sweeps down at the shaft
    xs = list(np.linspace(FOOT_X, x_face, 3)) + list(np.linspace(x_face, x_f0, 12))[1:] + list(np.linspace(x_f0, -0.6, 9))[1:]
    rings = []
    for x in xs:
        if x >= x_face:
            bot = z_low - drop
        elif x > x_f0:
            u = (x - x_f0) / (x_face - x_f0)
            bot = z_low - drop * (1.0 - math.sqrt(max(1.0 - u * u, 0.0)))
        else:
            bot = z_low
        wid = 0.50 + 0.12 * np.clip((x_f0 - x) / (x_f0 + 0.6), 0.0, 1.0)
        zc, hd = (z_top + bot) / 2, (z_top - bot) / 2
        rings.append([(float(x), cy * wid, zc + cx * hd) for (cx, cy, _) in g45.oval(1.0, 1.0, 0.0, 28, p=3.2)])
    Ra = np.array(rings)
    arm = gw.skin(Ra, "bracket", scale=1.0 / gw.CT, smooth=55.0, mat=WHITE)
    Pa = Ra.reshape(-1, 3)
    t = weather(Pa, seed + 1, FOOT_X)
    under = Pa[:, 2] < (Pa[:, 2].max() + Pa[:, 2].min()) / 2
    gw.stain(t, under, (0.82, 0.81, 0.76), np.ones(int(under.sum())) * 0.6)          # the dusty underside
    kit.tint_array(arm, t)
    K.add(arm)
    K.add(gw.cap(Ra[-1], "bracket_end", (-1, 0, 0), uv_axes=(1, 2), scale=1.0 / gw.CT, mat=WHITE), (0.84, 0.83, 0.79))
    K.add(gw.cap(R[-1], "shaft_top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.84, 0.83, 0.79))
    cradle(K, 0.0, 0.62)
    occ = [kit.block((2.8, 15.9, 1.8), (0, sy * 8.0, -0.9), chamfer=0.02) for sy in (-1, 1)]
    ob = gw.finish(K, "guideway_2045_pylon_lineside", ground=False, occluders=occ)
    P = shapes.verts_of(ob)
    over = P[np.abs(P[:, 0]) < 1.5]
    log(f"lineside: underside z {over[:, 2].min():.3f} over the track (|x| < 1.5); shaft x {P[P[:, 2] < -8, 0].min():.2f}..{P[P[:, 2] < -8, 0].max():.2f} "
        f"at depth; vertices in the car's envelope {g45.envelope_hits(P)}; tris {shapes.tri_count(ob)}")
    return ob


def build_plinth(a, b, name, seed):
    K = gw.Parts(seed)
    rings = [g45.oval(a, b, z, 40) for z in (-0.3, 0.05, 0.08)] + [g45.oval(a - 0.1, b - 0.1, 0.10, 40)]
    ob = gw.skin(np.array(rings), "plinth", scale=1.0 / gw.CT, smooth=50.0, mat=WHITE)
    kit.tint_array(ob, np.ones((len(rings) * 40, 3)) * np.array((0.80, 0.80, 0.74)))
    K.add(ob)
    K.add(gw.cap(rings[-1], "plinth_top", (0, 0, 1), uv_axes=(0, 1), scale=1.0 / gw.CT, mat=WHITE), (0.76, 0.78, 0.7))
    return gw.finish(K, name, ground=True)


def export_all():
    lib.reset()
    gw.gw_materials()
    g45.materials()
    made = []
    pieces = (
        ("guideway_2045_pylon_tall", build_tall, False, {"bottom_z": BOTTOM, "shaft": {"head_x": 1.2, "x_at_32m": 2.4}, "max_running_height": 30.0},
         "Tall Swift pylon (2045): the kit pylon's head and cradle on an oval shaft tapering all the way to z = -32. Origin on the running surface on its axis. "
         "Place it by its top and bury it at the ground: no stretching (a taller pylon shows more of the taper, so its foot is wider). For running heights up to 30 m."),
        ("guideway_2045_pylon_tall_foot", lambda: build_plinth(1.6, 1.15, "guideway_2045_pylon_tall_foot", 20), True, {},
         "Plinth for guideway_2045_pylon_tall, origin on the ground on the pylon's axis; fits its shaft at any height to 30 m."),
        ("guideway_2045_pylon_lineside", build_lineside, False, {"foot_x": FOOT_X, "bottom_z": BOTTOM, "arm_underside_z": round(ARM_Z - ARM_HALF, 3),
                                                                 "max_running_height": 30.0},
         "Lineside cantilever Swift pylon (2045): origin on the running surface over the beam's axis; its shaft stands 3.4 m to +X (turn 180 degrees for a foot on -X), "
         "an arm sweeps under the beam and carries the kit's cradle. Bury the shaft at the ground. The arm's underside is 2.32 m below the running surface."),
        ("guideway_2045_pylon_lineside_foot", lambda: build_plinth(1.0, 1.05, "guideway_2045_pylon_lineside_foot", 22), True, {},
         "Plinth for the lineside pylon, origin on the ground at the foot (x = 3.4 in the pylon's frame); keeps clear of the ballast shoulder at 2.3 m."),
    )
    for aid, fn, ground, extra, notes in pieces:
        ob = fn()
        e = {"era": 2045, "age": AGE, "texture_sets": ["guideway_white"]}
        e.update(extra)
        kw = {} if ground else {"wmask_ground_z": None}
        side = wb.export_asset(ob, aid, "track", vertex_color="ACTIVE", ground=ground, notes=notes, extra=e, strict=False, **kw)
        made.append((aid, side["tris"], "wmask" in side))
        shapes.remove(ob)
    log("EXPORT DONE: " + "; ".join(f"{a} {t}{'' if w else ' (no mask)'}" for a, t, w in made))


# ---------------------------------------------------------------- review

def review():
    """1. The guideway at 16 m over a terrace row, tall pylons in the back gardens. 2. Beside a wired railway, lineside pylons at
    the track's edge, beam over the track at 10 m. The Swift on both. From the exported files, on the flora ground."""
    from weather import assets, preview
    sys.path.append(os.path.join(HERE, "..", "flora"))
    import scene as flora_scene
    lib.reset()
    root = wb.export_dir()
    cache, placed = {}, []

    def load(cat, aid):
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

    def have(cat, aid):
        return os.path.exists(os.path.join(root, cat, aid + ".glb"))

    def put(cat, aid, x, y, z=0.0, rz=0.0, gz=None):
        if not have(cat, aid):
            log("missing " + aid)
            return None
        ob, side = load(cat, aid)
        c = shapes.duplicate(ob, f"x_{aid}_{len(placed)}")          # a full copy: the weathering preview swaps the mesh's own slots
        c.hide_render = c.hide_viewport = False
        c.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rz), 4, "Z")
        placed.append((c, side, gz))
        return c

    def train(x0, y0, z, rz=0.0):
        """The Swift's three cars from (x0, y0) along the line's +Y (turned by rz)."""
        M = Matrix.Rotation(math.radians(rz), 4, "Z")
        s_ = 0.0
        for aid in ("maglev_2045_lead_a", "maglev_2045_mid_a", "maglev_2045_lead_a_rear"):
            if not have("rolling", aid):
                continue
            with open(os.path.join(root, "rolling", aid + ".json")) as fh:
                L = float(json.load(fh).get("length") or 26.0)
            at = Vector((x0, y0, z)) + M @ Vector((0.0, s_ + L / 2, 0.0))
            for ob, sd, kind in assets.assemble(aid, at=tuple(at), rot_z=rz, weathered=False):
                everything_extra.append(ob)
            s_ += L + 0.3

    everything_extra = []
    # scene 1: a terrace row along Y (fronts to -X, back gardens to +X); the guideway crosses it along X at 16 m, over the house
    # at y = 0, with tall pylons in the back garden (x = 16) and at the street verge in front (x = -16)
    H1 = 16.0
    houses = [a for a in ("house_1890_terrace_a", "house_1890_terrace_b") if have("building", a)]
    for k in range(-5, 6):
        if houses:
            put("building", houses[k % len(houses)], 0.0, 8.0 * k, 0.0, -90.0)
    for k in range(-4, 4):
        put("track", "guideway_2045_beam_16m", 16.0 * k + 8.0, 0.0, H1, 90.0, gz=-H1)
    pylons1 = [-48.0, -16.0, 16.0, 48.0]
    for x in pylons1:
        put("track", "guideway_2045_pylon_tall", x, 0.0, H1, 90.0, gz=-H1)
        put("track", "guideway_2045_pylon_tall_foot", x, 0.0, -0.02, 90.0)
    train(30.0, 0.0, H1, 90.0)
    # scene 2: a wired 1965 double track along Y at x = 70 and 78; the guideway over the x = 70 track at 10 m, lineside pylons on its -X side
    H2 = 10.0
    xs = 70.0
    for xt in (xs, xs + 8.0):
        for k in range(-16, 16):
            put("track", "track_panel_concrete_2m", xt, 2.0 * k)
        for k in range(-4, 4):
            put("track", "track_catenary_wire_8m", xt, 8.0 * k)
    for y in (-40.0, 24.0):
        put("track", "track_catenary_mast_1965_a", xs + 8.0, y)
        put("track", "track_catenary_mast_1965_a", xs, y + 16.0)
    for k in range(-3, 3):
        put("track", "guideway_2045_beam_16m", xs, 16.0 * k + 8.0, H2, gz=-H2)
    for k in range(-1, 2):
        y = 32.0 * k
        put("track", "guideway_2045_pylon_lineside", xs, y, H2, 180.0, gz=-H2)
        put("track", "guideway_2045_pylon_lineside_foot", xs - FOOT_X, y, -0.02, 180.0)
    train(xs, -20.0, H2, 0.0)
    g = flora_scene.ground(size=260.0, step=1.0, seed=5, bare=[(x, 0.0, 3.0) for x in pylons1])
    V = shapes.verts_of(g)
    V[:, 2] = V[:, 2] * 0.15 - 0.03
    shapes.set_verts(g, V)
    bpy.context.view_layer.update()
    log(f"scene built: {len(placed)} pieces, {len(everything_extra)} train meshes")
    for c, sd, gz in placed:
        try:
            preview.apply(c, age=float(sd.get("age", AGE)), damp=0.3, soot=0.1, category=sd.get("category", "track"), mask=(sd.get("wmask") or {}).get("path"),
                          world=sd.get("category") == "track", ground=gz)
        except Exception as e:  # noqa: BLE001
            log(f"weathering preview failed on {c.name}: {e!r}")
    log("weathering preview on")
    everything = [c for c, _, _ in placed] + everything_extra + [g]
    GAME = dict(sun_az=292.0, sun_el=24.0)
    frames = [("g45t_1_terrace_far", "far", Vector((0.0, 0.0, 6.0)), 225.0), ("g45t_2_terrace_low", (60.0, 50.0, 4.0, 6.0), Vector((4.0, 0.0, 9.0)), 160.0),
              ("g45t_3_lineside_far", "far", Vector((xs, 0.0, 4.0)), 225.0), ("g45t_4_lineside_near", (30.0, 50.0, 4.0, 10.0), Vector((xs, 0.0, 6.0)), 200.0)]
    for name, shot, tgt, az in frames:
        try:
            wb.gamecam(everything, wb.out(name + ".jpg"), shot=shot, az=az, target=tgt, figure=False, ground=False, look="None", samples=SAMPLES, **GAME)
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
