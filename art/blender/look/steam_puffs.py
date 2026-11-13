"""Steam and smoke puffs for the game's exhaust: volumetric renders, lit from six sides.

    tools/buildpc/bl.sh look art/blender/look/steam_puffs.py [--quick]

What it makes (on the build PC, in C:\\ttd\\textures\\look; the game's importer is game/Tools/Editor/look_materials.py):

    steam_rtf.png   8 x 8 cells of 256 px. RGB = the puff lit from the Right, from the Top and from the Front
                    (the camera's side); A = how much of the background the puff hides.
    steam_lbb.png   the same cells lit from the Left, from the Bottom and from the Back (light coming through).

Four sequences of sixteen frames. A sequence follows one puff from a tight, knobbly knot of dense
steam to a torn wisp: the game plays it over the life of a particle and mixes the six lightings by
where the sun stands (the "six-way lighting" used for film-quality smoke in real time). Brightness
is stored as sqrt(value * ENCODE), so the dark side of a puff keeps its gradations in eight bits.

Each puff is a real scattering volume (Cycles, multiple scattering): a few soft masses, pushed
about by a slow noise, with cauliflower billows and fine wisps on top. Nothing is painted.

Previews for review go to art/out/look/: both atlases, and a sheet of frames re-lit from the
atlases the way the game does it (sun behind and to the left, and sun in front).
"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
from lib import compat, img  # noqa: E402
from lib.gpulock import gpu_lock  # noqa: E402

QUICK = "--quick" in sys.argv
CELL = 128 if QUICK else 256
SEQS, FRAMES, COLS = 4, 16, 8
SAMPLES = 48 if QUICK else 160
ENCODE = 0.5
OUT = os.path.abspath(os.environ.get("TTD_OUT", os.path.join("art", "out", "look")))   # absolute: Blender reads a relative render path from the drive root
TEX = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "look")
TMP = os.path.join(OUT, "_steam_tmp")


def clear():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def sun(name, toward_light, colour, strength):
    """A sun that shines from the direction `toward_light` (a vector from the puff to the light)."""
    data = bpy.data.lights.new(name, "SUN")
    data.energy = strength
    data.color = colour
    data.angle = math.radians(8.0)
    ob = bpy.data.objects.new(name, data)
    bpy.context.scene.collection.objects.link(ob)
    ob.rotation_euler = Vector(toward_light).normalized().to_track_quat("Z", "Y").to_euler()   # a lamp shines along its own -Z
    return ob


class Puff:
    """The volume: a cube from -1 to 1 whose density is a field built in shader nodes."""

    def __init__(self):
        bpy.ops.mesh.primitive_cube_add(size=2.0)
        self.ob = bpy.context.active_object
        mat = bpy.data.materials.new("puff")
        mat.use_nodes = True
        nt = mat.node_tree
        for n in list(nt.nodes):
            nt.nodes.remove(n)
        self.nt = nt
        N, L = nt.nodes.new, nt.links.new

        def math_node(op, a, b=None, clamp=False):
            n = N("ShaderNodeMath")
            n.operation = op
            n.use_clamp = clamp
            for i, v in enumerate((a, b)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    L(v, n.inputs[i])
            return n

        def vmath(op, a, b=None):
            n = N("ShaderNodeVectorMath")
            n.operation = op
            for i, v in enumerate((a, b)):
                if v is None:
                    continue
                if isinstance(v, (tuple, list)):
                    n.inputs[i].default_value = v
                else:
                    L(v, n.inputs[i])
            return n

        coord = N("ShaderNodeTexCoord")
        P = coord.outputs["Object"]

        # A slow noise pushes the whole shape about: this is what rolls from frame to frame.
        self.warp_off = vmath("ADD", P, (0.0, 0.0, 0.0))
        wn = N("ShaderNodeTexNoise")
        wn.noise_dimensions = "3D"
        wn.inputs["Scale"].default_value = 1.15
        wn.inputs["Detail"].default_value = 2.0
        wn.inputs["Roughness"].default_value = 0.5
        L(self.warp_off.outputs[0], wn.inputs["Vector"])
        centred = vmath("SUBTRACT", wn.outputs["Color"], (0.5, 0.5, 0.5))
        self.warp_amp = vmath("SCALE", centred.outputs[0])
        self.warp_amp.inputs[3].default_value = 0.5
        Pw = vmath("ADD", P, self.warp_amp.outputs[0]).outputs[0]

        # A few soft masses, joined smoothly.
        self.blobs = []
        field = None
        for i in range(5):
            d = vmath("DISTANCE", Pw, (0.0, 0.0, 0.0))
            inv = math_node("DIVIDE", d.outputs["Value"], 0.5)
            b = math_node("SUBTRACT", 1.0, inv.outputs[0])
            self.blobs.append((d, inv))
            if field is None:
                field = b.outputs[0]
            else:
                m = math_node("SMOOTH_MAX", field, b.outputs[0])
                m.inputs[2].default_value = 0.25
                field = m.outputs[0]

        # Cauliflower: rounded billows at two sizes.
        def billow(scale, amp):
            off = vmath("ADD", Pw, (0.0, 0.0, 0.0))
            v = N("ShaderNodeTexVoronoi")
            v.voronoi_dimensions = "3D"
            v.feature = "SMOOTH_F1"
            v.inputs["Scale"].default_value = scale
            v.inputs["Smoothness"].default_value = 0.55
            L(off.outputs[0], v.inputs["Vector"])
            bump = math_node("SUBTRACT", 0.55, v.outputs["Distance"])
            return off, v, math_node("MULTIPLY", bump.outputs[0], amp)

        self.b1_off, self.b1, b1 = billow(2.4, 0.9)
        self.b2_off, self.b2, b2 = billow(5.2, 0.42)
        # Wisps: fine fractal noise, stronger as the puff ages.
        fn = N("ShaderNodeTexNoise")
        fn.noise_dimensions = "3D"
        fn.inputs["Scale"].default_value = 4.5
        fn.inputs["Detail"].default_value = 6.0
        fn.inputs["Roughness"].default_value = 0.62
        self.fine_off = vmath("ADD", Pw, (0.0, 0.0, 0.0))
        L(self.fine_off.outputs[0], fn.inputs["Vector"])
        fine = math_node("SUBTRACT", fn.outputs[0], 0.5)
        self.fine_amp = math_node("MULTIPLY", fine.outputs[0], 0.5)

        total = math_node("ADD", field, b1.outputs[0])
        total = math_node("ADD", total.outputs[0], b2.outputs[0])
        total = math_node("ADD", total.outputs[0], self.fine_amp.outputs[0])
        self.erode = math_node("SUBTRACT", total.outputs[0], 0.1)
        gain = math_node("MULTIPLY", self.erode.outputs[0], 3.2, clamp=True)
        # Nothing may touch the walls of the cell.
        r = vmath("LENGTH", P)
        edge = math_node("SUBTRACT", 0.97, r.outputs["Value"])
        edge = math_node("MULTIPLY", edge.outputs[0], 6.0, clamp=True)
        dens = math_node("MULTIPLY", gain.outputs[0], edge.outputs[0])
        self.density = math_node("MULTIPLY", dens.outputs[0], 9.0)

        vol = N("ShaderNodeVolumePrincipled")
        vol.inputs["Color"].default_value = (0.995, 0.995, 0.995, 1.0)
        vol.inputs["Anisotropy"].default_value = 0.35
        L(self.density.outputs[0], vol.inputs["Density"])
        out = N("ShaderNodeOutputMaterial")
        L(vol.outputs["Volume"], out.inputs["Volume"])
        self.ob.data.materials.append(mat)

    def pose(self, seq, t):
        """Sequence `seq` at age t (0 a fresh knot .. 1 a torn wisp)."""
        rng = np.random.default_rng(1905 + seq * 77)
        base = rng.uniform(-50.0, 50.0, 3)
        roll = rng.normal(0.0, 1.0, 3)
        roll /= np.linalg.norm(roll)
        # The masses start close together and drift apart; the youngest frames are one knobbly ball.
        spread = 0.20 + 0.34 * t
        for i, (d, inv) in enumerate(self.blobs):
            c = rng.normal(0.0, 1.0, 3)
            c = c / np.linalg.norm(c) * rng.uniform(0.35, 1.0) * spread
            c[2] += 0.10 * t * (1.0 if i % 2 else -0.4)          # it rises unevenly
            d.inputs[1].default_value = tuple(float(x) for x in c)
            inv.inputs[1].default_value = float(rng.uniform(0.42, 0.60) * (0.80 + 0.22 * t))
        o = base + roll * (0.55 * t)
        self.warp_off.inputs[1].default_value = tuple(float(x) for x in o)
        self.warp_amp.inputs[3].default_value = 0.30 + 0.55 * t
        self.b1_off.inputs[1].default_value = tuple(float(x) for x in base[::-1] + roll * (0.25 * t))
        self.b2_off.inputs[1].default_value = tuple(float(x) for x in base * 0.37 - roll * (0.35 * t))
        self.fine_off.inputs[1].default_value = tuple(float(x) for x in base * 1.7 + roll * (0.6 * t))
        self.fine_amp.inputs[1].default_value = 0.25 + 0.75 * t
        self.erode.inputs[1].default_value = 0.06 + 0.50 * t * t + 0.10 * t
        self.density.inputs[1].default_value = 10.0 - 4.5 * t


def render_cell(scene, path):
    scene.render.filepath = path
    with gpu_lock(label="look steam"):
        bpy.ops.render.render(write_still=True)
    return img.load(path + ".exr" if not path.endswith(".exr") else path)


def main():
    clear()
    scene = bpy.context.scene
    device = compat.setup_hip(scene, True)
    print("steam_puffs: device", device, "cell", CELL, "samples", SAMPLES)
    scene.render.resolution_x = scene.render.resolution_y = CELL
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = True
    compat.set_image_format(scene.render.image_settings, "OPEN_EXR", "RGBA")
    try:
        scene.render.image_settings.color_depth = "32"
    except Exception as e:  # noqa: BLE001
        print("steam_puffs: EXR depth:", e)
    cy = scene.cycles
    cy.samples = SAMPLES
    cy.use_adaptive_sampling = False
    cy.use_denoising = False
    cy.max_bounces = 24
    cy.volume_bounces = 16          # the glow of steam is light scattered many times
    cy.transparent_max_bounces = 8
    for name, value in (("volume_step_rate", 0.5), ("volume_max_steps", 512), ("volume_biased", False)):
        if hasattr(cy, name):
            try:
                setattr(cy, name, value)
            except Exception as e:  # noqa: BLE001
                print("steam_puffs:", name, e)
    world = bpy.data.worlds.new("black")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0, 0, 0, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.0
    scene.world = world

    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = 2.0
    cam = bpy.data.objects.new("cam", cam_data)
    scene.collection.objects.link(cam)
    cam.location = (0.0, -6.0, 0.0)
    cam.rotation_euler = (math.radians(90.0), 0.0, 0.0)      # looks along +Y: image right is +X, image up is +Z
    scene.camera = cam

    puff = Puff()
    S = math.pi                                              # a white wall facing a sun of this strength renders as 1
    rtf = [sun("right", (1, 0, 0), (1, 0, 0), S), sun("top", (0, 0, 1), (0, 1, 0), S), sun("front", (0, -1, 0), (0, 0, 1), S)]
    lbb = [sun("left", (-1, 0, 0), (1, 0, 0), S), sun("bottom", (0, 0, -1), (0, 1, 0), S), sun("back", (0, 1, 0), (0, 0, 1), S)]

    os.makedirs(TMP, exist_ok=True)
    os.makedirs(TEX, exist_ok=True)
    rows = SEQS * FRAMES // COLS
    A = np.zeros((rows * CELL, COLS * CELL, 4), np.float32)
    B = np.zeros_like(A)
    peak = 0.0
    for seq in range(SEQS):
        for f in range(FRAMES):
            puff.pose(seq, f / (FRAMES - 1.0))
            idx = seq * FRAMES + f
            y, x = (idx // COLS) * CELL, (idx % COLS) * CELL
            for lamps, other, atlas, tag in ((rtf, lbb, A, "a"), (lbb, rtf, B, "b")):
                for ob in lamps:
                    ob.hide_render = False
                for ob in other:
                    ob.hide_render = True
                px = render_cell(scene, os.path.join(TMP, f"{tag}_{idx:02d}.exr"))
                peak = max(peak, float(px[..., :3].max()))
                a = np.clip(px[..., 3:4], 0.0, 1.0)
                # Cycles gives colour already multiplied by coverage; the game wants the puff's own brightness.
                rgb = px[..., :3] / np.maximum(a, 1e-3)
                rgb = np.where(a > 0.004, rgb, 0.0)
                atlas[y:y + CELL, x:x + CELL, :3] = np.sqrt(np.clip(rgb * ENCODE, 0.0, 1.0))
                atlas[y:y + CELL, x:x + CELL, 3:] = a
        print(f"steam_puffs: sequence {seq + 1} of {SEQS} done")
    print(f"steam_puffs: brightest value {peak:.3f} (stored as sqrt(v * {ENCODE}); above {1.0 / ENCODE:.1f} it clips)")
    # Where the puff is absent, carry its edge colour outward, so filtering never mixes in black.
    for atlas in (A, B):
        atlas[..., :3] = img.bleed(atlas[..., :3], atlas[..., 3])
    img.save(os.path.join(TEX, "steam_rtf.png"), A)
    img.save(os.path.join(TEX, "steam_lbb.png"), B)
    print("steam_puffs: wrote", os.path.join(TEX, "steam_rtf.png"), "and steam_lbb.png")

    # ---- previews
    def decode(atlas):
        return atlas[..., :3] ** 2 / ENCODE

    def relit(light, bg, sun_col=(1.0, 0.86, 0.66), sky=(0.30, 0.40, 0.56)):
        lx, ly, lz = light / np.linalg.norm(light)
        a, b = decode(A), decode(B)
        direct = (lx * lx) * (a[..., 0] if lx > 0 else b[..., 0]) + (ly * ly) * (a[..., 1] if ly > 0 else b[..., 1]) + (lz * lz) * (a[..., 2] if lz > 0 else b[..., 2])
        amb = (a.sum(-1) + b.sum(-1)) / 6.0
        col = direct[..., None] * np.array(sun_col, np.float32) * 1.25 + amb[..., None] * np.array(sky, np.float32) * 0.9
        al = A[..., 3:4]
        return img.to_srgb(np.clip(col * al + np.array(bg, np.float32) * (1.0 - al), 0.0, 1.0))

    small = lambda a: img.resize(a, 1024, a.shape[0] * 1024 // a.shape[1])  # noqa: E731
    img.save_jpg(os.path.join(OUT, "steam_atlas_rtf.jpg"), small(img.over(np.concatenate([A[..., :3] ** 2 / ENCODE, A[..., 3:]], -1), (0.12, 0.14, 0.18))), 86)
    img.save_jpg(os.path.join(OUT, "steam_atlas_lbb.jpg"), small(img.over(np.concatenate([B[..., :3] ** 2 / ENCODE, A[..., 3:]], -1), (0.12, 0.14, 0.18))), 86)
    img.save_jpg(os.path.join(OUT, "steam_relit_backlit.jpg"), small(relit(np.array([-0.55, 0.45, -0.70]), (0.16, 0.20, 0.17))), 86)
    img.save_jpg(os.path.join(OUT, "steam_relit_sidelit.jpg"), small(relit(np.array([-0.80, 0.50, 0.33]), (0.16, 0.20, 0.17))), 86)
    for name in os.listdir(TMP):
        os.remove(os.path.join(TMP, name))
    os.rmdir(TMP)
    print("STEAM_PUFFS_OK")


main()
