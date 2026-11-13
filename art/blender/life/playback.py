"""Plays the animated life back from the exported files alone, the way the engine will, and films it from the game camera.

    tools/buildpc/bl.sh life art/blender/life/playback.py [--views=far,walk,herd] [--frames=48] [--step=1] [--start=0]

For every asset it reads <id>.glb, <id>.json and <id>_vat_pos.exr from the export folder and nothing else: the mesh's second
UV layer (`vat`) gives each vertex its column, the sidecar's vat block gives each clip its rows, and a frame is the rest
mesh plus that row of offsets. So this is also the check that the files say what docs/art/asset-contract.md
("Animated life") says they say. It prints, per asset, what it found: columns in range, frame 0 of the first clip equal to
the rest mesh, the feet of every walk on the ground.

The scene is a meadow (the review stage: real grass, an evening sun) with a path: people walking both ways, a group talking, people at work, a herd, a dog, hens, a duck
and birds overhead, every one on its own clock. Frames go to work/play/<view>_NNN.jpg on the build PC (make the film there with
ffmpeg); every sixth frame comes back in art/out/life/play/ for looking at.
"""
import json
import math
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import bpy  # noqa: E402
from mathutils import Matrix  # noqa: E402
import common as C  # noqa: E402
from common import shapes, wb  # noqa: E402
import stage  # noqa: E402

EXPORT = os.path.join(wb.export_dir(), "life")
ASSETS = {}
REPORTS = []


def _opt(name, default):
    for a in sys.argv:
        if a.startswith("--" + name + "="):
            return a.split("=", 1)[1]
    return default


def load(aid):
    """The asset as the engine gets it: mesh, column of every vertex, offsets [row, column, xyz], the sidecar's vat block."""
    if aid in ASSETS:
        return ASSETS[aid]
    side = json.load(open(os.path.join(EXPORT, aid + ".json")))
    vat = side["vat"]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=os.path.join(EXPORT, aid + ".glb"))
    new = [o for o in bpy.data.objects if o not in before]
    ob = [o for o in new if o.type == "MESH"][0]
    me = ob.data
    me.transform(ob.matrix_world)
    ob.parent = None
    ob.matrix_world = Matrix.Identity(4)
    for o in new:
        if o is not ob:
            bpy.data.objects.remove(o)
    nl = len(me.loops)
    uv = np.empty(nl * 2, np.float32)
    layer = me.uv_layers[1]                              # the vat layer is the second one
    try:
        layer.data.foreach_get("uv", uv)
    except Exception:  # noqa: BLE001
        layer.uv.foreach_get("vector", uv)
    vi = np.empty(nl, np.int32)
    me.loops.foreach_get("vertex_index", vi)
    W, H = vat["verts"], vat["rows"]
    col = np.full(len(me.vertices), -1, np.int64)
    col[vi] = np.floor(uv[0::2] * W).astype(np.int64)
    img = bpy.data.images.load(os.path.join(EXPORT, vat["pos"]))
    img.colorspace_settings.name = "Non-Color"
    w, h = img.size
    px = np.empty(w * h * 4, np.float32)
    img.pixels.foreach_get(px)
    A = px.reshape(h, w, 4)[::-1, :, :3]                 # row 0 is the top of the picture
    bpy.data.images.remove(img)
    rest = shapes.verts_of(ob).copy()
    c0 = vat["clips"][0]
    report = {"id": aid, "glb_verts": len(me.vertices), "columns": W, "rows": H, "texture": [w, h], "uv_layers": [l.name for l in me.uv_layers],
              "columns_ok": bool(col.min() >= 0 and col.max() < W and (w, h) == (W, H)),
              "frame0_is_rest_mm": round(float(np.abs(A[c0["row"]][col]).max()) * 1000, 3)}
    for c in vat["clips"]:
        P = rest[None] + A[c["row"]:c["row"] + c["frames"]][:, col]
        report.setdefault("clips", {})[c["name"]] = {"frames": c["frames"], "lowest_z_cm": [round(float(P[:, :, 2].min(1).min()) * 100, 2), round(float(P[:, :, 2].min(1).max()) * 100, 2)],
                                                     "loop_seam_mm": round(float(np.abs(A[c["row"] + c["frames"]] - A[c["row"] if c.get("loop", True) else c["row"] + c["frames"] - 1]).max()) * 1000, 3)}
    try:                                                 # the normal texture against the normals Blender gives the imported rest mesh
        nimg = bpy.data.images.load(os.path.join(EXPORT, vat["nrm"]))
        nimg.colorspace_settings.name = "Non-Color"
        nw, nh = nimg.size
        q = np.empty(nw * nh * 4, np.float32)
        nimg.pixels.foreach_get(q)
        bpy.data.images.remove(nimg)
        Nt = (q.reshape(nh, nw, 4)[::-1, :, :3] * 2.0 - 1.0)[c0["row"]][col]
        vn = np.empty(len(me.vertices) * 3, np.float32)
        me.vertices.foreach_get("normal", vn)
        vn = vn.reshape(-1, 3)
        ln = np.linalg.norm(Nt, axis=1)
        ang = np.degrees(np.arccos(np.clip((Nt * vn).sum(1) / np.maximum(ln, 1e-6), -1.0, 1.0)))
        report["normals"] = {"texture": [nw, nh], "length": [round(float(ln.min()), 3), round(float(ln.max()), 3)],
                             "against_mesh_deg": {"median": round(float(np.median(ang)), 1), "p95": round(float(np.percentile(ang, 95)), 1)}}
    except Exception as e:  # noqa: BLE001
        report["normals"] = {"error": repr(e)}
    print("PLAY " + json.dumps(report))
    REPORTS.append(report)
    C.hide(ob)
    ASSETS[aid] = (ob, col, A, vat, rest)
    return ASSETS[aid]


class Actor:
    def __init__(self, aid, clip, pos, heading, phase=0, z=0.0):
        """heading: degrees, 0 = facing -Y (south), 90 = facing +X... turned about Z; the figure walks the way it faces."""
        src, self.col, self.A, vat, self.rest = load(aid)
        self.clip = [c for c in vat["clips"] if c["name"] == clip][0]
        self.ob = src.copy()
        self.ob.data = src.data.copy()
        bpy.context.scene.collection.objects.link(self.ob)
        self.ob.hide_render = False
        self.ob.hide_viewport = False
        t = math.radians(heading)
        self.R = np.array([[math.cos(t), -math.sin(t), 0], [math.sin(t), math.cos(t), 0], [0, 0, 1.0]])
        self.dir = self.R @ np.array([0.0, -1.0, 0.0])
        self.pos = np.array([pos[0], pos[1], z], float)
        self.phase = phase

    def pose(self, t):
        c = self.clip
        f = (t + self.phase) % c["frames"]
        P = self.rest + self.A[c["row"] + f][self.col]
        travel = c.get("stride_m", 0.0) * t / c["frames"]
        shapes.set_verts(self.ob, P @ self.R.T + self.pos + self.dir * travel)


def cast():
    """The meadow. Camera stands south-west: screen right is south-east, so the path runs north-west to south-east."""
    se, nw = 45.0, 225.0                      # headings: a figure faces -Y at 0; turned 45 degrees it faces south-east, 225 north-west
    a = []
    path = lambda s, off=0.0: (s * 0.7071 + off * 0.7071, -s * 0.7071 + off * 0.7071)       # noqa: E731  s along the path, off across it
    a += [Actor("person_man_a", "walk", path(-9.0, -3.0), se, 0), Actor("person_woman_a", "walk", path(-7.4, -3.5), se, 9),
          Actor("person_child_a", "run", path(-13.0, -2.4), se, 4), Actor("person_traveller_a", "walk", path(-3.0, -3.2), se, 17),
          Actor("person_man_b", "walk", path(9.0, -4.4), nw, 11), Actor("person_woman_c", "walk", path(6.0, -4.9), nw, 23),
          Actor("person_traveller_b", "walk", path(12.5, -4.2), nw, 5), Actor("person_child_b", "walk", path(4.6, -4.3), nw, 14),
          Actor("person_stationmaster_a", "walk", path(1.5, -3.0), se, 20), Actor("person_guard_a", "walk", path(15.0, -4.8), nw, 2)]
    a += [Actor("person_man_c", "idle", path(-1.0, -6.2), 20.0, 30), Actor("person_woman_b", "idle", path(0.3, -6.6), 250.0, 80),
          Actor("person_man_a", "talk", path(3.2, -6.9), 100.0, 50), Actor("person_woman_a", "talk", path(4.2, -6.7), 280.0, 120),
          Actor("person_porter_a", "push", path(-15.0, -5.2), se, 7), Actor("person_guard_a", "wave", path(7.5, -7.4), 200.0, 0)]
    for aid in ("person_seated_a", "person_seated_b", "person_driver_a"):         # they need a seat under them: read and checked, not filmed
        load(aid)
    a += [Actor("person_labourer_a", "work_shovel", (-13.0, 9.0), 200.0, 0), Actor("person_farmhand_a", "work_hoe", (-10.5, 10.5), 230.0, 40),
          Actor("person_mower_a", "work_scythe", (-7.5, 12.0), 300.0, 10), Actor("person_smith_a", "work_hammer", (-15.5, 6.0), 250.0, 20),
          Actor("person_angler_a", "work_fish", (-17.0, 2.5), 240.0, 60)]
    a += [Actor("animal_cow_a", "idle", (3.0, 8.0), 30.0, 0), Actor("animal_cow_b", "graze", (6.5, 6.0), 250.0, 60), Actor("animal_cow_a_brown", "graze", (9.5, 9.5), 140.0, 120),
          Actor("animal_cow_b_brown", "walk", (0.5, 12.0), 280.0, 9), Actor("animal_cow_c", "lie", (7.0, 11.5), 200.0, 30), Actor("animal_cow_c_brown", "lie", (11.0, 6.0), 60.0, 150),
          Actor("animal_cow_b", "walk", (13.0, 12.5), 100.0, 20), Actor("animal_cow_a", "graze", (4.0, 14.5), 330.0, 200)]
    a += [Actor("animal_sheep_a", "graze", (14.0, 1.0), 20.0, 0), Actor("animal_sheep_b", "graze", (15.5, 2.6), 200.0, 70), Actor("animal_sheep_a", "walk", (12.2, 3.0), 300.0, 5),
          Actor("animal_sheep_b", "idle", (16.5, 0.2), 120.0, 40), Actor("animal_sheep_a", "trot", (18.5, 4.5), 250.0, 3), Actor("animal_sheep_b", "walk", (13.2, -0.4), 60.0, 12),
          Actor("animal_sheep_c", "lie", (17.2, 2.4), 300.0, 20), Actor("animal_hen_a", "idle", path(-7.7, -9.0), 200.0, 50)]
    a += [Actor("animal_horse_c", "graze", (-2.5, 6.0), 210.0, 0), Actor("animal_horse_a", "walk", (-6.0, 3.2), se, 8), Actor("animal_horse_c", "idle", (-0.5, 16.0), 150.0, 90)]
    a += [Actor("animal_dog_a", "trot", path(-11.0, -1.6), se, 0), Actor("animal_dog_a", "sit", path(1.6, -7.4), 60.0, 30),
          Actor("animal_hen_a", "peck", path(-7.0, -8.0), 100.0, 0), Actor("animal_hen_a", "peck", path(-6.4, -8.7), 300.0, 70), Actor("animal_hen_a", "walk", path(-8.2, -8.4), se, 4),
          Actor("animal_duck_a", "waddle", path(10.5, -8.2), nw, 0), Actor("animal_duck_a", "waddle", path(11.1, -8.4), nw, 7)]
    a += [Actor("animal_rook_a", "fly", (-16.0, -2.0), 285.0, 0, z=7.0), Actor("animal_rook_a", "fly", (-18.0, 2.0), 290.0, 11, z=8.5), Actor("animal_rook_a", "glide", (-6.0, 14.0), 300.0, 20, z=10.0),
          Actor("animal_starling_a", "fly", (2.0, -12.0), 20.0, 0, z=4.0), Actor("animal_starling_a", "fly", (2.6, -12.6), 22.0, 6, z=4.3), Actor("animal_starling_a", "fly", (1.5, -13.0), 18.0, 13, z=3.8),
          Actor("animal_rook_a", "perch", (1.0, 4.0), 200.0, 0), Actor("animal_starling_a", "perch", (1.6, 4.3), 150.0, 60)]
    return a


VIEWS = {
    # name: (shot, target, resolution, samples)
    "far": ("far", (0.0, 1.0, 1.0), (1920, 1080), 24),
    "walk": ((34.0, 85.0, 2.0, 30.0), (0.0, -4.5, 0.9), (1920, 1080), 28),
    "herd": ((46.0, 85.0, 2.0, 30.0), (8.0, 7.0, 0.9), (1920, 1080), 28),
}


def main():
    C.reset()
    views = [v for v in _opt("views", "far,walk,herd").split(",") if v in VIEWS]           # --views=none: read and check only
    frames = int(_opt("frames", "48"))
    step = int(_opt("step", "1"))
    start = int(_opt("start", "0"))                     # to go on with a film where an earlier run stopped
    actors = cast()
    for aid in ("prop_life_washing_a",):                 # read and checked when it exists
        if os.path.exists(os.path.join(EXPORT, aid + ".json")):
            actors.append(Actor(aid, "wind", (-9.0, -9.5), 45.0, 0))
    json.dump(REPORTS, open(wb.out("play", "report.json"), "w"), indent=1)
    objs = [a.ob for a in actors]
    work = os.path.join(os.getcwd(), "work", "play")
    os.makedirs(work, exist_ok=True)
    for v in views:
        shot, target, res, samples = VIEWS[v]
        for i, t in enumerate(range(0, frames, step)):
            if t < start:
                continue
            for a in actors:
                a.pose(t)
            bpy.context.view_layer.update()
            p = os.path.join(work, f"{v}_{i:03d}.jpg")
            stage.shoot(objs, p, shot, target, az=225.0, res=res, samples=samples)        # real grass, evening sun
            if i % 6 == 0:
                shutil.copyfile(p, wb.out("play", f"{v}_{i:03d}.jpg"))
    print("PLAY done")


if __name__ == "__main__":
    main()
