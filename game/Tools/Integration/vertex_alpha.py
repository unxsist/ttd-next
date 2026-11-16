"""Reads back an imported static mesh's vertex colours (the source model's mesh description: what the importer kept).
Prints the distinct alpha bytes (round(a * 255)) and a few RGB samples. For art-town's paint codes in vertex alpha.
    tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Integration/vertex_alpha.py <asset id> [category]"""
import sys

import unreal

asset_id = sys.argv[1] if len(sys.argv) > 1 else "prop_town_paint_test"
category = sys.argv[2] if len(sys.argv) > 2 else "prop"
path = f"/Game/Generated/Assets/{category}/{asset_id}/SM_{asset_id}"
sm = unreal.EditorAssetLibrary.load_asset(path)
if not sm:
    unreal.log(f"=== VALPHA no mesh at {path}")
    sys.exit(0)
desc = sm.get_static_mesh_description(0)
n = desc.get_vertex_instance_count()
# 5.8 has no get_vertex_instance_color on StaticMeshDescription: the colour is the "VertexInstanceColor" attribute
def colour(i):
    vid = unreal.VertexInstanceID(i)
    for name in ("get_vertex_instance_color",):
        if hasattr(desc, name):
            return getattr(desc, name)(vid)
    for name in ("get_vertex_instance_vector4_attribute", "get_vertex_instance_attribute_vector4"):
        if hasattr(desc, name):
            return getattr(desc, name)(vid, "VertexInstanceColor", 0)
    raise AttributeError("no colour reader; candidates: " + ", ".join(m for m in dir(desc) if "attribute" in m or "color" in m))
alphas, raw, rgb = {}, set(), []
try:
    colour(0)
except Exception as e:
    unreal.log(f"=== VALPHA {e}")
    sys.exit(0)
for i in range(n):
    c = colour(i)
    b = round(c.w * 255.0) if hasattr(c, "w") else round(c.a * 255.0)
    alphas[b] = alphas.get(b, 0) + 1
    raw.add(round((c.w if hasattr(c, "w") else c.a) * 255.0, 3))
    if i < 6:
        rgb.append(tuple(round(v, 4) for v in ((c.x, c.y, c.z) if hasattr(c, "x") else (c.r, c.g, c.b))))
unreal.log(f"=== VALPHA {asset_id}: {n} vertex instances; nanite {sm.get_editor_property('nanite_settings').enabled}")
unreal.log(f"=== VALPHA distinct alpha bytes ({len(alphas)}): {sorted(alphas)}")
off = sorted(r for r in raw if abs(r - round(r)) > 0.01)
unreal.log(f"=== VALPHA alpha*255 not whole (first 10): {off[:10]}")
unreal.log(f"=== VALPHA rgb samples: {rgb}")
