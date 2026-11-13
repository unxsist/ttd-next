"""Review renders of the world textures from the game camera: Cycles on the build PC's GPU, the spring sun of the style bible.

    tools/buildpc/bl.sh world art/tools/world_review.py LABEL [name ...] [--shot=far|mid|near] [--cols=5]

Without names it takes the batch called LABEL (terrain, building, railway_nature, water). Every texture goes on a sample at
true scale, built from the library on the build PC (C:\\ttd\\textures\\world, so run world_textures.py first), with its albedo,
normal map and ORM wired the way the README tells asset builders to:

    surfaces seen from above   an 8 x 8 m slab, one game tile, lying on the ground (4.4 m in a batch that also has walls)
    wall surfaces              a 4 m wide, 3 m high wall block facing the camera
    roof surfaces              a 4 x 3 m slab pitched at 45 degrees
    bark                       a trunk 0.6 m thick and 3 m high
    leaf and blossom surfaces  a lumpy 3 m crown

Writes art/out/world/review_LABEL.jpg (pulled back by bl.sh). These renders are diagnostics, not game assets.
"""
import json
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "art", "blender"))

from ttd import wb  # noqa: E402

LIB = os.path.join(os.environ.get("TTD_TEXTURES", r"C:\ttd\textures"), "world")
ROOFS = ("roof_tile_clay", "roof_slate", "thatch")
GROUND = ("paving_flagstone", "cobblestone", "ballast_fine", "coal", "moss")
SLAB = 7.9


def material(e):
    """The library material exactly as the README's snippet builds it."""
    m = bpy.data.materials.new("m_" + e["name"])
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]

    def image(kind, data):
        n = nt.nodes.new("ShaderNodeTexImage")
        n.image = bpy.data.images.load(os.path.join(LIB, e["files"][kind]), check_existing=True)
        if data:
            n.image.colorspace_settings.name = "Non-Color"
        return n

    if e["name"] == "water_ripples":  # a height map: shown as what it is for, poured-resin water with its normal map
        bsdf.inputs["Base Color"].default_value = (0.012, 0.115, 0.105, 1.0)
    else:
        nt.links.new(image("albedo", False).outputs["Color"], bsdf.inputs["Base Color"])
    sep = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(image("orm", True).outputs["Color"], sep.inputs["Color"])
    nt.links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    nt.links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nt.links.new(image("normal", True).outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def box_uv(ob, covers, wrap_u=None):
    """UVs in metres over the tile size, projected along each face's main axis (or wrapped round the Z axis for a trunk)."""
    me = ob.data
    uv = me.uv_layers.new(name="UVMap") if not me.uv_layers else me.uv_layers[0]
    for poly in me.polygons:
        n = poly.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for li in poly.loop_indices:
            co = ob.matrix_world @ me.vertices[me.loops[li].vertex_index].co
            if wrap_u:
                ang = math.atan2(co.y - wrap_u[1], co.x - wrap_u[0]) / (2 * math.pi)
                if ang < -0.4999 and (ob.matrix_world @ poly.center).y - wrap_u[1] > 0:  # keep the seam face in one piece
                    ang += 1.0
                uv.data[li].uv = (ang * wrap_u[2], co.z / covers[1])
            elif ax == 2:
                uv.data[li].uv = (co.x / covers[0], co.y / covers[1])
            elif ax == 1:
                uv.data[li].uv = (co.x / covers[0], co.z / covers[1])
            else:
                uv.data[li].uv = (co.y / covers[0], co.z / covers[1])


def new_object(name, bm):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def slab(name, sx, sy, sz, at, pitch=0.0):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(sx, sy, sz), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=0.03, segments=2, affect="EDGES")
    ob = new_object(name, bm)
    ob.rotation_euler = (pitch, 0, 0)
    ob.location = at
    bpy.context.view_layer.update()
    return ob


def trunk(name, at):
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, segments=48, radius1=0.3, radius2=0.3, depth=3.0, cap_ends=True)
    ob = new_object(name, bm)
    ob.location = (at[0], at[1], 1.5)
    bpy.context.view_layer.update()
    for p in ob.data.polygons:
        p.use_smooth = True
    return ob


def crown(name, at):
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=5, radius=1.5)
    for v in bm.verts:
        d = v.co.normalized()
        v.co = d * (1.5 + 0.28 * noise.noise(d * 1.6 + Vector(at)) + 0.10 * noise.noise(d * 4.0))
    ob = new_object(name, bm)
    ob.location = (at[0], at[1], 1.7)
    bpy.context.view_layer.update()
    for p in ob.data.polygons:
        p.use_smooth = True
    return ob


def sample(e, at):
    nme, c = e["name"], e["covers_m"]
    if nme.startswith("bark_"):
        ob = trunk(nme, at)
        box_uv(ob, c, wrap_u=(at[0], at[1], max(1, round(2 * math.pi * 0.3 / c[0]))))
    elif e["class"] == "leaf":
        ob = crown(nme, at)
        box_uv(ob, c)
    elif nme in ROOFS:
        ob = slab(nme, 4.0, 3.0, 0.2, (at[0], at[1], 1.2), pitch=math.radians(45))
        # the roof's own plane carries the UVs: u across, v up the slope
        me = ob.data
        uv = me.uv_layers.new(name="UVMap")
        for poly in me.polygons:
            for li in poly.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                uv.data[li].uv = ((co.x + at[0]) / c[0], co.y / c[1])
    elif e.get("tiles") == "v":  # a strip (a lane): as wide as the texture, laid along its length
        ob = slab(nme, c[0], 7.9, 0.3, (at[0], at[1], 0.05))
        me = ob.data
        uv = me.uv_layers.new(name="UVMap")
        for poly in me.polygons:
            for li in poly.loop_indices:
                co = me.vertices[me.loops[li].vertex_index].co
                uv.data[li].uv = (co.x / c[0] + 0.5, (co.y + at[1]) / c[1])
    elif e["view"] == "top-down" or nme in GROUND:
        ob = slab(nme, SLAB, SLAB, 0.3, (at[0], at[1], 0.05))
        box_uv(ob, c)
    else:
        ob = slab(nme, 4.0, 0.5, 3.0, (at[0], at[1], 1.5))
        box_uv(ob, c)
    ob.data.materials.append(material(e))
    return ob


def main(argv):
    opt = {a[2:].partition("=")[0]: a[2:].partition("=")[2] or "1" for a in argv if a.startswith("--")}
    pos = [a for a in argv if not a.startswith("--")]
    label, names = pos[0], pos[1:]
    with open(os.path.join(LIB, "index.json")) as f:
        index = {e["name"]: e for e in json.load(f)["textures"]}
    if not names:
        names = [n for n, e in index.items() if e["batch"] == label]
    names = [n for n in names if n in index]
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    big = all(index[n]["view"] == "top-down" or n in GROUND for n in names)  # a batch of ground: whole 8 m tiles
    step = (8.0, 8.0) if big else (5.2, 6.0)
    global SLAB
    SLAB = 7.9 if big else 4.4
    cols = int(opt.get("cols", "5" if big else "5"))
    rows = (len(names) + cols - 1) // cols
    obs = []
    for i, n in enumerate(names):
        cx = (i % cols - (cols - 1) / 2) * step[0]
        cy = ((rows - 1) / 2 - i // cols) * step[1]
        obs.append(sample(index[n], (cx, cy, 0.0)))
    width = cols * step[0]
    shot = opt.get("shot")
    if shot is None:
        # the camera looks along the grid's diagonal, so the layout's width and depth both spread across the picture and up it:
        # frame the whole grid (the "far" shot shows about 40 m across at 150 m)
        span = (width + rows * step[1]) / math.sqrt(2.0)
        need = max(span + 4.0, (span * math.sin(math.radians(40.0)) + 5.0) * 16.0 / 9.0)
        dist = max(60.0, need / 40.0 * 150.0 * 1.05)
        shot = (dist, 135.0, 2.0, 40.0)
    path = wb.out(f"review_{label}.jpg")
    wb.gamecam(obs, path, shot=shot, figure=True, ground=True, samples=96, res=(2400, 1350), target=(0.0, 0.0, 0.5 if big else 1.2))
    print("review", path, names)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
