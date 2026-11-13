"""Turns on Nanite "Preserve Area" for every imported mesh that has a foliage_ slot (leaves, blossom,
hedges, ground cover), without importing anything again.

Nanite's simplification removes small disconnected triangles as a mesh gets small on screen, so a
crown thins to bare wood at exactly the distance the game is played from; with Preserve Area the
leaves that remain are enlarged to keep the crown's coverage (docs/art/review/flora/README.md,
"Nanite"). import_assets.py sets it on import; this is for content that was imported before it did,
or copied from a checkout whose importer did not.

  tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Editor/foliage_setup.py
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, PROJECT_DIR, log  # noqa: E402


def main():
    manifest = json.load(open(os.environ.get("WB_MANIFEST") or os.path.join(PROJECT_DIR, "Content", "Data", "assets.json")))["assets"]
    leafy = changed = failed = 0
    for asset_id in sorted(manifest):
        entry = manifest[asset_id]
        if entry.get("category") != "nature":
            continue
        mesh = unreal.load_asset(entry["mesh"].split(".")[0])
        if mesh is None:
            log(f"foliage: {asset_id} is in the manifest but does not load")
            failed += 1
            continue
        slots = [str(m.get_editor_property("material_slot_name")).lower() for m in mesh.get_editor_property("static_materials")]
        if not any(n.startswith("foliage_") for n in slots):
            continue
        leafy += 1
        settings = mesh.get_editor_property("nanite_settings")
        # Unreal 5.8: shape_preservation (NONE, PRESERVE_AREA, VOXELIZE); the older preserve_area flag is gone from Python.
        keep_area = unreal.NaniteShapePreservation.PRESERVE_AREA
        if settings.get_editor_property("enabled") and settings.get_editor_property("shape_preservation") == keep_area:
            continue
        settings.set_editor_property("enabled", True)
        settings.set_editor_property("shape_preservation", keep_area)
        mesh.set_editor_property("nanite_settings", settings)   # setting the property rebuilds the mesh (the editor subsystem does not exist in the headless commandlet)
        if EAL.save_loaded_asset(mesh):
            changed += 1
        else:
            failed += 1
            log(f"foliage: {asset_id} could not be saved (is a game running on this content?)")
    log(f"FOLIAGE_SETUP_OK {leafy} meshes with a foliage slot, {changed} changed, {failed} failed")


main()
