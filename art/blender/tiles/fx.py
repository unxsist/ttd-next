"""Effects meshes of step 1a: the steam puff the game spawns at the engine's chimney (rising, growing, fading by
per-instance custom data 0 in M_TileSteam). A soft, lumpy ball of radius about 1 m, origin at its centre.
Usage: bl.sh <label> art/blender/tiles/fx.py
"""
import os
import sys

import bmesh
import bpy
from mathutils import Vector, noise

sys.path.append(os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402


def puff():
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=3, radius=1.0)
    for v in bm.verts:
        d = v.co.normalized()
        v.co = d * (1.0 + 0.16 * noise.noise(d * 2.2) + 0.06 * noise.noise(d * 5.0 + Vector((3, 1, 2))))
        v.co.z *= 0.9
    me = bpy.data.meshes.new("puff")
    bm.to_mesh(me)
    bm.free()
    g = C.Geo()
    ids = [g.vert(v.co) for v in me.vertices]
    for p in me.polygons:
        g.face([ids[i] for i in p.vertices], "fx_steam", smooth=True)
    return g


if __name__ == "__main__":
    C.clear_scene()
    C.export_asset(puff().to_object("fx_steam_puff"), "fx_steam_puff", {"origin": "centre; radius about 1 m", "material": "M_TileSteam (alpha in per-instance custom data 0)"})
