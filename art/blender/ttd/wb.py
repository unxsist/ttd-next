"""Project helpers for every job: the export that enforces docs/art/asset-contract.md, and the game-camera
review render that puts every asset under the same sun, on the same ground, through the same lens.

    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))   # art/blender
    from lib import shapes, export
    from ttd import wb

    wb.export_asset(ob, "house_cottage_a", "building", footprint_tiles=[1, 1], anchors={"chimney_a": [1.2, 0.4, 6.8]})
    wb.gamecam(ob, wb.out("house_cottage_a_far.jpg"), shot="far")
    wb.gamecam(ob, wb.out("house_cottage_a_near.jpg"), shot="near")

Owned by the plan. Do not edit; if it is wrong or missing something, work around it in your own folder and
say so in your report.
"""
import json
import math
import os
import re

import bpy
from mathutils import Vector

from lib import compat, export, shapes

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))

TILE = 8.0          # metres per tile
LEVEL = 1.0         # metres per height level
GAUGE = 1.435       # metres between the inner rail faces
RAIL_TOP = 0.45     # metres from the terrain surface to the top of the rail

CATEGORIES = ("rolling", "roadveh", "ship", "aircraft", "airport", "track", "road", "building", "nature", "prop", "life")
SLOT_PREFIXES = ("m_", "glass_", "foliage_", "emit_", "nosnow_")
TRI_CEILING = {"rolling": 250_000, "roadveh": 35_000, "ship": 150_000, "aircraft": 150_000, "airport": 80_000, "track": 60_000, "road": 40_000, "building": 60_000, "nature": 40_000, "prop": 8_000, "life": 3_000}
ID_RE = re.compile(r"^[a-z][a-z0-9_]*$")
WMASK_CATEGORIES = ("rolling", "roadveh", "ship", "aircraft", "airport", "track", "road", "building", "prop")
WMASK_SPIN_KINDS = ("wheelset", "coupling_rod", "connecting_rod", "crosshead", "rotor")


def export_dir():
    """Where .glb files and sidecars go: %TTD_EXPORT% on the build PC, art/export in the repo otherwise."""
    return os.environ.get("TTD_EXPORT") or os.path.join(ROOT, "art", "export")


def out(*parts):
    """A path under this run's output folder (pulled back to the small machine by tools/buildpc/bl.sh). Creates the folder."""
    base = os.environ.get("TTD_OUT") or os.path.join(ROOT, "art", "out", "local")
    if not os.path.isabs(base):
        base = os.path.join(os.getcwd(), base)
    p = os.path.join(base, *parts)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    return p


def _r(v, n=4):
    return [round(float(x), n) for x in v]


def export_asset(ob, asset_id, category, *, footprint_tiles=None, length=None, parts=None, anchors=None, notes="",
                 vertex_color="NONE", ground=True, strict=True, extra=None, part_kind=None, wmask=None,
                 wmask_ground_z="auto"):
    """Exports one mesh object as <category>/<asset_id>.glb with its sidecar, after checking the contract.

      ob               one mesh object (join first: shapes.join). Scale and rotation applied.
      footprint_tiles  [x_tiles, y_tiles] for things that stand on tiles; None for vehicles and free props.
      length           vehicles: length over couplers in metres.
      parts            moving parts: [{"mesh": id, "kind": "wheelset", "at": [x, y, z], ...}]. Each part is its own
                       export_asset call with part=True semantics: pass ground=False for it.
      anchors          {"smoke": [x, y, z], ...} in Blender metres relative to the origin.
      vertex_color     "NONE", or "ACTIVE" when the mesh carries baked AO/tint (RGB) and sway (A).
      ground           True: the origin must be at the base centre on the ground (buildings, props, nature).
                       False: no origin check (rolling stock, moving parts, track).
      strict           raise on contract problems (default) instead of only printing them.
      part_kind        when this mesh is a moving part of another asset, its kind from the contract ("wheelset",
                       "coupling_rod", "connecting_rod", "crosshead", "bogie", "rotor", "foliage", ...); None for
                       a root asset. Used by the weathering mask (spinning parts get no run-off streaks).
      wmask            bake the weathering mask (docs/art/weathering.md): adds the UV layer `wmask` to the mesh,
                       writes <asset_id>_wmask.png next to the .glb and a "wmask" entry in the sidecar. Default:
                       on for rolling, track, building and prop; off for nature and life. TTD_WMASK=0 switches
                       it off everywhere.
      wmask_ground_z   height of the implied ground for contact grime: "auto" (0 for things on the ground,
                       -0.17 for rolling stock, none for moving parts), a number, or None for none (pieces whose
                       z = 0 is not the ground, such as a viaduct deck: pass None or the real ground height).
    Returns the sidecar dict."""
    problems = []
    if not ID_RE.match(asset_id):
        problems.append(f"id '{asset_id}': lowercase letters, digits and underscores only")
    if category not in CATEGORIES:
        problems.append(f"category '{category}': one of {CATEGORIES}")
    if ob.type != "MESH":
        raise ValueError("export_asset takes one mesh object; join the parts first (shapes.join)")
    sc = ob.matrix_world.to_scale()
    if max(abs(sc.x - 1), abs(sc.y - 1), abs(sc.z - 1)) > 1e-4:
        problems.append("scale is not applied (shapes.apply_transform)")
    eul = ob.matrix_world.to_euler()
    if max(abs(eul.x), abs(eul.y), abs(eul.z)) > 1e-4:
        problems.append("rotation is not applied (shapes.apply_transform)")
    slots = [m.name for m in ob.data.materials if m]
    if not slots:
        problems.append("no material slots")
    for s in slots:
        if not s.startswith(SLOT_PREFIXES):
            problems.append(f"material slot '{s}': must start with one of {SLOT_PREFIXES}")
    used = set(p.material_index for p in ob.data.polygons)
    for i, m in enumerate(ob.data.materials):
        if m and i not in used:
            problems.append(f"material slot '{m.name}' is unused")
    lo, hi = shapes.bounds([ob])
    ext = hi - lo
    if ground:
        size = max(ext.x, ext.y, 1e-6)
        cx, cy = (lo.x + hi.x) / 2, (lo.y + hi.y) / 2
        if abs(cx) > 0.08 * size or abs(cy) > 0.08 * size:
            problems.append(f"origin: bounding box centre is at ({cx:.2f}, {cy:.2f}), expected the footprint centre at (0, 0)")
        if lo.z > 0.0:
            problems.append(f"origin: lowest point is {lo.z:.3f} m above the ground; sink it 5 to 15 cm below z = 0")
        if lo.z < -1.5:
            problems.append(f"origin: lowest point is {lo.z:.2f} m; is the origin on the ground?")
    if footprint_tiles is not None:
        fx, fy = footprint_tiles
        margin = 0.5
        if ext.x > fx * TILE - 2 * margin + 1e-3 or ext.y > fy * TILE - 2 * margin + 1e-3:
            problems.append(f"footprint: {ext.x:.2f} x {ext.y:.2f} m does not fit {fx} x {fy} tiles with {margin} m margin "
                            f"({fx * TILE - 2 * margin:.1f} x {fy * TILE - 2 * margin:.1f} m)")
    tris = shapes.tri_count(ob)
    if category in TRI_CEILING and tris > TRI_CEILING[category]:
        problems.append(f"{tris} triangles, over the {TRI_CEILING[category]} guideline for '{category}'")
    for p in problems:
        print(f"contract: {asset_id}: {p}")
    if problems and strict:
        raise RuntimeError(f"{asset_id}: {len(problems)} contract problem(s), see above (strict=False to export anyway)")

    wm = None
    if wmask if wmask is not None else category in WMASK_CATEGORIES:
        try:
            from weather import masks
            if wmask_ground_z == "auto":
                gz = None if part_kind else {"rolling": -0.17}.get(category, 0.0)
            else:
                gz = wmask_ground_z
            wm = masks.bake(ob, asset_id, os.path.join(export_dir(), category), ground_z=gz, spin=part_kind in WMASK_SPIN_KINDS)
            if wm:
                wm.pop("path", None)
        except Exception as e:  # noqa: BLE001  (a failed mask must not lose the export)
            if os.environ.get("TTD_WMASK_STRICT") == "1":
                raise
            print(f"WMASK FAILED for {asset_id}: {type(e).__name__}: {e} (exported without a weathering mask; say so in your report)")
            wm = None

    path = os.path.join(export_dir(), category, asset_id + ".glb")
    info = export.export_glb(ob, path, vertex_color=vertex_color)
    side = {
        "id": asset_id,
        "category": category,
        "footprint_tiles": footprint_tiles,
        "length": length,
        "bounds": {"min": _r(lo), "max": _r(hi)},
        "parts": parts or [],
        "anchors": {k: _r(v) for k, v in (anchors or {}).items()},
        "tris": int(info["tris"]),
        "materials": slots,
        "vertex_color": vertex_color != "NONE",
        "textures": int(info.get("images", 0)),
        "bytes": int(info["bytes"]),
        "problems": problems,
        "notes": notes,
    }
    if part_kind:
        side["part_kind"] = part_kind
    if wm:
        side["wmask"] = wm
    if extra:
        side.update(extra)
    with open(os.path.join(export_dir(), category, asset_id + ".json"), "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
    print(f"exported {category}/{asset_id}: {side['tris']} tris, {side['bytes'] / 1e6:.2f} MB, slots {slots}")
    return side


# ---------------------------------------------------------------- the game camera

SHOTS = {
    # name: (distance m, lens mm, f-stop, elevation deg)
    "far": (150.0, 135.0, 1.4, 40.0),     # gameplay zoom: about 40 m of ground across the frame
    "mid": (70.0, 135.0, 1.4, 40.0),      # about 19 m across
    "near": (30.0, 85.0, 2.0, 32.0),      # close cinematic: about 13 m across
    "macro": (12.0, 85.0, 2.8, 22.0),     # the hero detail shot: about 5 m across
}


def _grass_material():
    m = bpy.data.materials.new("_review_grass")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    noise = nt.nodes.new("ShaderNodeTexNoise")
    noise.inputs["Scale"].default_value = 0.12
    noise.inputs["Detail"].default_value = 6.0
    fine = nt.nodes.new("ShaderNodeTexNoise")
    fine.inputs["Scale"].default_value = 9.0
    fine.inputs["Detail"].default_value = 3.0
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.3
    ramp.color_ramp.elements[0].color = (0.10, 0.20, 0.035, 1)
    ramp.color_ramp.elements[1].position = 0.75
    ramp.color_ramp.elements[1].color = (0.24, 0.36, 0.07, 1)
    mix = nt.nodes.new("ShaderNodeMixRGB")
    mix.blend_type = "MULTIPLY"
    mix.inputs["Fac"].default_value = 0.35
    nt.links.new(noise.outputs["Fac"], ramp.inputs["Fac"])
    nt.links.new(ramp.outputs["Color"], mix.inputs["Color1"])
    nt.links.new(fine.outputs["Color"], mix.inputs["Color2"])
    nt.links.new(mix.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.95
    bump = nt.nodes.new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = 0.25
    nt.links.new(fine.outputs["Fac"], bump.inputs["Height"])
    nt.links.new(bump.outputs["Normal"], bsdf.inputs["Normal"])
    return m


def gamecam(objects, path, shot="far", az=225.0, target=None, res=(1920, 1080), samples=96, figure=True, ground=True,
            sun_az=292.0, sun_el=35.0, tilt_shift=True, look="AgX - Punchy", ground_z=0.0, keep=False):
    """Renders the objects the way the game shows them: the classic tilted view through a long lens, in the spring sun
    of the style bible (35 degrees up from the west-north-west), on grass, with a 1.7 m figure for scale. Cycles on the GPU.

      shot     "far" (150 m, gameplay zoom), "mid" (70 m), "near" (30 m), "macro" (12 m), or (distance, lens_mm, fstop, elevation)
      az       where the camera stands, in degrees clockwise from north (+Y); 225 = south-west, looking north-east across the
               tile grid's diagonal (the classic view), so the sun rakes across from the left: west faces lit,
               south faces in soft shade, and the -Y front of the asset is in view
      target   the point looked at; default the centre of the objects' bounds at a third of their height
      ground   False for rolling stock on your own track bed, or when your scene has its own ground
      ground_z height of the review ground (use -0.45 for rolling stock whose z = 0 is the rail top and that has no track under it)
    Writes a JPEG (or PNG by extension) and returns the path. Lights, camera and ground are removed again unless keep."""
    objects = list(objects) if isinstance(objects, (list, tuple)) else [objects]
    scene = bpy.context.scene
    made = []
    dist, lens, fstop, el = SHOTS[shot] if isinstance(shot, str) else shot
    lo, hi = shapes.bounds(objects)
    if target is None:
        target = Vector(((lo.x + hi.x) / 2, (lo.y + hi.y) / 2, lo.z + (hi.z - lo.z) / 3))
    target = Vector(target)

    if ground:
        bpy.ops.mesh.primitive_plane_add(size=1200.0, location=(target.x, target.y, ground_z))
        g = bpy.context.active_object
        g.name = "_review_ground"
        g.data.materials.append(_grass_material())
        made.append(g)
    if figure:
        from lib import rig
        fig = rig.human_proxy(1.7)
        fig.location = (hi.x + 1.2, lo.y - 0.6, ground_z)
        mat = bpy.data.materials.new("_review_figure")
        mat.diffuse_color = (0.75, 0.2, 0.15, 1)
        mat.use_nodes = True
        mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.75, 0.2, 0.15, 1)
        fig.data.materials.clear()
        fig.data.materials.append(mat)
        made.append(fig)

    sun_data = bpy.data.lights.new("_review_sun", "SUN")
    sun_data.energy = 4.2
    sun_data.color = (1.0, 0.93, 0.80)
    sun_data.angle = math.radians(1.6)
    sun = bpy.data.objects.new("_review_sun", sun_data)
    scene.collection.objects.link(sun)
    a, e = math.radians(sun_az), math.radians(sun_el)
    to_sun = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e)))
    sun.rotation_euler = (-to_sun).to_track_quat("-Z", "Y").to_euler()
    made.append(sun)

    world = bpy.data.worlds.new("_review_world")
    world.use_nodes = True
    bg = world.node_tree.nodes["Background"]
    bg.inputs["Color"].default_value = (0.42, 0.58, 1.0, 1)
    bg.inputs["Strength"].default_value = 0.55
    old_world = scene.world
    scene.world = world

    cam_data = bpy.data.cameras.new("_review_cam")
    cam_data.lens = lens
    cam_data.sensor_width = 36.0
    cam_data.clip_start = 0.5
    cam_data.clip_end = 5000.0
    cam = bpy.data.objects.new("_review_cam", cam_data)
    scene.collection.objects.link(cam)
    a, e = math.radians(az), math.radians(el)
    off = Vector((math.sin(a) * math.cos(e), math.cos(a) * math.cos(e), math.sin(e))) * dist
    cam.location = target + off
    cam.rotation_euler = (-off).to_track_quat("-Z", "Y").to_euler()
    if tilt_shift:
        cam_data.dof.use_dof = True
        cam_data.dof.focus_distance = dist
        cam_data.dof.aperture_fstop = fstop
    made.append(cam)
    old_cam = scene.camera
    scene.camera = cam

    compat.setup_hip(scene, True)
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.render.resolution_x, scene.render.resolution_y = res
    scene.render.resolution_percentage = 100
    scene.render.film_transparent = False
    try:
        scene.view_settings.view_transform = "AgX"
        scene.view_settings.look = look
    except Exception:  # noqa: BLE001  (look names differ between versions)
        pass
    is_jpg = path.lower().endswith((".jpg", ".jpeg"))
    compat.set_image_format(scene.render.image_settings, "JPEG" if is_jpg else "PNG", "RGB", "8", 90)
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    scene.render.filepath = os.path.abspath(path)
    from lib import gpulock      # in a child Blender on the build PC: this process holds no video memory (lib/gpulock.py)
    gpulock.render(scene=scene, label="(gamecam)")
    print(f"gamecam: {path} ({shot}, {dist:.0f} m, {lens:.0f} mm)")

    if not keep:
        scene.camera = old_cam
        scene.world = old_world
        for o in made:
            data = o.data
            bpy.data.objects.remove(o, do_unlink=True)
            if isinstance(data, bpy.types.Mesh) and data.users == 0:
                bpy.data.meshes.remove(data)
        bpy.data.worlds.remove(world)
    return path
