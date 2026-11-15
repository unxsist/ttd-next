"""Nanite "preserve area" off on every imported mesh that is not a plant (manifest category != nature): it enlarged a
building's flat roofs into white sheets as the mesh got small on screen (v0.5b). Meshes already right are left alone.
    tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Integration/preserve_area_fix.py"""
import json
import os

import unreal

EAL = unreal.EditorAssetLibrary
keep = unreal.NaniteShapePreservation.PRESERVE_AREA
none = unreal.NaniteShapePreservation.NONE
manifest = os.path.join(unreal.Paths.project_dir(), "Content", "Data", "assets.json")
with open(manifest, encoding="utf-8") as f:
    assets = json.load(f)["assets"]
fixed = []
for aid, e in sorted(assets.items()):
    if e.get("category") == "nature":
        continue
    mesh = unreal.load_asset(e.get("mesh", ""))
    if not isinstance(mesh, unreal.StaticMesh):
        continue
    st = mesh.get_editor_property("nanite_settings")
    if st.get_editor_property("shape_preservation") == keep:
        st.set_editor_property("shape_preservation", none)
        mesh.set_editor_property("nanite_settings", st)
        EAL.save_loaded_asset(mesh)
        fixed.append(aid)
unreal.log(f"=== PRESERVE_AREA_FIX off on {len(fixed)} meshes: {', '.join(fixed[:60])}{' ...' if len(fixed) > 60 else ''}")
