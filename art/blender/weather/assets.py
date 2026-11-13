"""Reading exported assets back into Blender (the weathering lead tests on other areas' exports, never on their sources)."""
import json
import os

import bpy

EXPORT = os.environ.get("TTD_EXPORT") or r"C:\ttd\export"
WEATHER = os.environ.get("TTD_WEATHER") or r"C:\ttd\weather"
WX_EXPORT = os.path.join(WEATHER, "export")
OVERLAYS = os.path.join(WEATHER, "overlays")


def reset():
    """An empty scene (keeps add-ons: the glTF importer and Cycles)."""
    bpy.ops.wm.read_factory_settings(use_empty=True)


def sidecar(category, asset_id, root=None):
    p = os.path.join(root or EXPORT, category, asset_id + ".json")
    with open(p, encoding="utf-8") as f:
        return json.load(f)


def find(asset_id, root=None):
    """The category an id lives in."""
    root = root or EXPORT
    for cat in sorted(os.listdir(root)):
        if os.path.exists(os.path.join(root, cat, asset_id + ".glb")):
            return cat
    raise FileNotFoundError(asset_id)


def import_glb(path, name=None):
    """Imports one .glb and returns its mesh object (the contract: one mesh per file). Empties the importer adds are removed."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path, merge_vertices=False)
    new = [o for o in bpy.data.objects if o not in before]
    meshes = [o for o in new if o.type == "MESH"]
    if not meshes:
        raise RuntimeError("no mesh in " + path)
    bpy.context.view_layer.update()
    if len(meshes) > 1:
        for o in bpy.context.view_layer.objects:
            o.select_set(False)
        for o in meshes:
            o.select_set(True)
        bpy.context.view_layer.objects.active = meshes[0]
        bpy.ops.object.join()
    ob = meshes[0]
    mw = ob.matrix_world.copy()
    ob.parent = None
    ob.matrix_world = mw
    for o in new:
        if o.type != "MESH" and o.name in bpy.data.objects:
            bpy.data.objects.remove(o, do_unlink=True)
    if name:
        ob.name = name
    bpy.context.view_layer.update()
    return ob


def load(asset_id, category=None, weathered=True, at=(0.0, 0.0, 0.0), rot_z=0.0):
    """One exported asset as (object, sidecar). weathered=True reads the copy that carries the wmask UV layer
    (C:\\ttd\\weather\\export); its sidecar then has a "wmask" entry with the absolute path of the mask in "path"."""
    root = WX_EXPORT if weathered else EXPORT
    category = category or find(asset_id, root)
    side = sidecar(category, asset_id, root)
    ob = import_glb(os.path.join(root, category, asset_id + ".glb"), asset_id)
    if weathered and "wmask" in side:
        side["wmask"]["path"] = os.path.join(root, category, side["wmask"]["file"])
        # the importer names UV layers UVMap, UVMap.001, ...: give the mask's layer its name back
        i = side["wmask"].get("texcoord", len(ob.data.uv_layers) - 1)
        if 0 <= i < len(ob.data.uv_layers):
            ob.data.uv_layers[i].name = "wmask"
    import math
    from mathutils import Matrix
    ob.matrix_world = Matrix.Translation(at) @ Matrix.Rotation(math.radians(rot_z), 4, "Z")
    bpy.context.view_layer.update()
    return ob, side


def assemble(asset_id, at=(0.0, 0.0, 0.0), rot_z=0.0, weathered=True):
    """An asset with its moving parts in place (wheels, bogies, rods at the positions its sidecar gives):
    [(object, sidecar, part kind or "")], the asset itself first."""
    import math
    from mathutils import Matrix
    out = []
    base = Matrix.Translation(at) @ Matrix.Rotation(math.radians(rot_z), 4, "Z")

    def place(aid, M, kind, parts):
        ob, side = load(aid, weathered=weathered)
        ob.matrix_world = M
        out.append((ob, side, kind))
        for p in (parts if parts is not None else side.get("parts", [])):
            if isinstance(p, dict) and p.get("mesh"):
                try:
                    place(p["mesh"], M @ Matrix.Translation(p.get("at", (0, 0, 0))), p.get("kind", ""), p.get("parts", []) or None)
                except FileNotFoundError:
                    print("assemble: missing part", p["mesh"])

    place(asset_id, base, "", None)
    bpy.context.view_layer.update()
    return out
