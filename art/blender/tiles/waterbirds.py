"""Water birds for the lakes and rivers (night-life, 2026-11-22): a mute swan and a mallard pair, gliding on the water
(game/Source/Waybill/Private/WbTownLife.cpp). Seen from above at the game camera: the white swan with its curved neck
and orange bill, the drake's green head and the duck's brown. Rigid meshes: they glide, they do not flap.

Pivot at the waterline under the body's middle, the head to +X; the hull reaches a little below the waterline.
Vertex colour on one slot each (sc_bird: Tint x vertex colour in M_TileAsset), imported with the rocks under
/Game/Tiles/Scenery (the sc_ group of art/unreal/tiles_assets.py).

Usage: tools/buildpc/bl.sh night-life art/blender/tiles/waterbirds.py   -> C:\\ttd\\export\\tiles\\sc_swan.glb, sc_duck_m, sc_duck_f
"""
import math
import os
import sys

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

C.PALETTE["sc_bird"] = ((1.0, 1.0, 1.0), 0.75, 0.0)


def ring(x, ry, rz, zc, n=10):
    return [(x, ry * math.cos(2 * math.pi * k / n), zc + rz * math.sin(2 * math.pi * k / n)) for k in range(n)]


def loft(g, prof, col_of, n=10, cap_front=None, cap_back=None):
    """Rings along X: prof = [(x, half width, half height, centre z)]; col_of(i, k) -> colour of the band's face."""
    rings = [[g.vert(p) for p in ring(x, ry, rz, zc, n)] for x, ry, rz, zc in prof]
    for i, (a, b) in enumerate(zip(rings, rings[1:])):
        for k in range(n):
            g.face([a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]], "sc_bird", col=col_of(i, k), smooth=True)
    if cap_back is not None:
        t = g.vert(cap_back[0])
        for k in range(n):
            g.face([rings[0][(k + 1) % n], rings[0][k], t], "sc_bird", col=cap_back[1], smooth=True)
    if cap_front is not None:
        t = g.vert(cap_front[0])
        for k in range(n):
            g.face([rings[-1][k], rings[-1][(k + 1) % n], t], "sc_bird", col=cap_front[1], smooth=True)
    return rings


def tube(g, pts, radii, col_of, n=8, tip=None):
    """A tube through points (x, z) in the XZ plane with radii; rings turned to the path's direction."""
    rings = []
    for i, ((x, z), r) in enumerate(zip(pts, radii)):
        a = pts[max(0, i - 1)]
        b = pts[min(len(pts) - 1, i + 1)]
        dx, dz = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dz) or 1.0
        nx, nz = -dz / ln, dx / ln       # normal in XZ
        rings.append([g.vert((x + nx * r * math.sin(2 * math.pi * k / n), r * math.cos(2 * math.pi * k / n), z + nz * r * math.sin(2 * math.pi * k / n))) for k in range(n)])
    for i, (a, b) in enumerate(zip(rings, rings[1:])):
        for k in range(n):
            g.face([a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]], "sc_bird", col=col_of(i), smooth=True)
    if tip is not None:
        t = g.vert(tip[0])
        for k in range(n):
            g.face([rings[-1][k], rings[-1][(k + 1) % n], t], "sc_bird", col=tip[1], smooth=True)
    return rings


WHITE = (0.95, 0.95, 0.93)
SHADE = (0.86, 0.86, 0.84)
BILL = (0.93, 0.42, 0.12)
BLACK = (0.06, 0.06, 0.06)


def swan():
    """A mute swan, 1.5 m: a boat-shaped body riding high, the wings raised a little over the back, the neck in an S."""
    g = C.Geo()
    # body: tail (x -0.7) to breast (x 0.55); flat-ish below, the back rising to the folded wings
    prof = [(-0.72, 0.03, 0.03, 0.16), (-0.6, 0.12, 0.09, 0.14), (-0.4, 0.23, 0.15, 0.13), (-0.1, 0.27, 0.18, 0.13),
            (0.2, 0.25, 0.17, 0.13), (0.42, 0.18, 0.14, 0.14), (0.55, 0.08, 0.09, 0.18)]
    loft(g, prof, lambda i, k: WHITE if k < 6 else SHADE, cap_back=((-0.78, 0.0, 0.2), WHITE), cap_front=((0.58, 0.0, 0.22), WHITE))
    # the folded wings, a little raised: two shells over the back
    for s in (1, -1):
        pts = [(-0.62, s * 0.06, 0.27), (-0.3, s * 0.2, 0.36), (0.1, s * 0.22, 0.36), (0.32, s * 0.12, 0.3), (0.05, s * 0.04, 0.34), (-0.35, s * 0.04, 0.36)]
        if s < 0:
            pts = pts[::-1]
        g.poly(pts, "sc_bird", col=WHITE)
    # the neck: from the breast up in an S to the head, the bill pointing down and forward
    neck = [(0.5, 0.2), (0.6, 0.36), (0.64, 0.55), (0.6, 0.72), (0.58, 0.84), (0.64, 0.92)]
    tube(g, neck, [0.07, 0.055, 0.045, 0.042, 0.045, 0.05], lambda i: WHITE)
    # head and bill (orange, a black knob at its root)
    head = [(0.6, 0.9), (0.68, 0.93), (0.74, 0.92)]
    tube(g, head, [0.055, 0.05, 0.035], lambda i: WHITE)
    tube(g, [(0.74, 0.92), (0.78, 0.905)], [0.035, 0.03], lambda i: BLACK)
    tube(g, [(0.78, 0.905), (0.86, 0.87)], [0.028, 0.012], lambda i: BILL, tip=((0.88, 0.0, 0.86), BILL))
    return g


def duck(drake):
    """A mallard, 0.6 m: the drake with a green head, white collar, chestnut breast and grey back; the duck all
    mottled brown. Both with a yellow-orange bill."""
    g = C.Geo()
    body = (0.55, 0.56, 0.56) if drake else (0.45, 0.33, 0.21)
    back = (0.42, 0.40, 0.36) if drake else (0.36, 0.26, 0.16)
    breast = (0.42, 0.22, 0.13) if drake else (0.50, 0.37, 0.24)
    tail = (0.12, 0.12, 0.12) if drake else (0.38, 0.28, 0.18)
    prof = [(-0.3, 0.02, 0.02, 0.1), (-0.24, 0.07, 0.05, 0.09), (-0.12, 0.12, 0.08, 0.08), (0.04, 0.13, 0.085, 0.08),
            (0.16, 0.11, 0.08, 0.085), (0.24, 0.06, 0.06, 0.1)]
    loft(g, prof, lambda i, k: (tail if i == 0 else breast if i >= 3 else (back if 2 <= k <= 3 else body)),
         cap_back=((-0.33, 0.0, 0.12), tail), cap_front=((0.26, 0.0, 0.12), breast))
    head_c = (0.15, 0.5, 0.2) if drake else (0.42, 0.31, 0.2)
    # neck and head: short, upright
    tube(g, [(0.2, 0.13), (0.23, 0.2), (0.24, 0.25)], [0.045, 0.04, 0.042],
         lambda i: ((0.9, 0.9, 0.88) if (drake and i == 0) else head_c))
    tube(g, [(0.22, 0.26), (0.27, 0.275), (0.3, 0.265)], [0.05, 0.045, 0.03], lambda i: head_c)
    bill = (0.85, 0.7, 0.2) if drake else (0.75, 0.5, 0.2)
    tube(g, [(0.3, 0.265), (0.36, 0.25)], [0.022, 0.01], lambda i: bill, tip=((0.37, 0.0, 0.248), bill))
    return g


def review():
    """A close look from above at the game camera's tilt: the birds on a flat blue-grey plane."""
    import bpy
    C.review_world()
    bpy.ops.mesh.primitive_plane_add(size=12, location=(0, 0, 0))
    pl = bpy.context.active_object
    m = bpy.data.materials.new("water")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.08, 0.13, 0.15, 1)
    pl.data.materials.append(m)
    for name, fn, x, y, yaw in (("sc_swan", swan, 0.0, 0.0, 0.3), ("sc_swan2", swan, -1.6, 1.2, 0.5), ("sc_duck_m", lambda: duck(True), 1.8, -1.0, 2.2),
                                ("sc_duck_f", lambda: duck(False), 2.4, -0.4, 2.0)):
        ob = fn().to_object(name)
        ob.location = (x, y, 0)
        ob.rotation_euler = (0, 0, yaw)
    C.game_camera((0.4, 0.0, 0.3), 6.5, yaw=60.0, res=(1200, 800))
    out = os.environ.get("TTD_OUT", ".")
    os.makedirs(out, exist_ok=True)
    C.render_still(os.path.join(out, "waterbirds.jpg"), samples=32, label="night-life")


if __name__ == "__main__":
    C.clear_scene()
    if "review" in sys.argv:
        review()
        sys.exit(0)
    meta = {"origin": "the waterline under the body's middle; head to +X", "material": "sc_bird: vertex colour"}
    C.export_asset(swan().to_object("sc_swan"), "sc_swan", dict(meta, length_m=1.66))
    C.export_asset(duck(True).to_object("sc_duck_m"), "sc_duck_m", dict(meta, length_m=0.7))
    C.export_asset(duck(False).to_object("sc_duck_f"), "sc_duck_f", dict(meta, length_m=0.7))
