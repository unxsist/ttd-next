"""After an import of the ground cover (grass_tuft_*, flowers_patch_*, reeds_clump_*, lily_pads_*):
turns on Nanite "Preserve Area" for those meshes.

The plants are many small separate triangles (blades, leaves). Nanite's simplification removes
small disconnected triangles as a mesh gets small on screen, so a meadow thins to nothing at
exactly the distance the game is played from; with Preserve Area the blades that remain are
enlarged to keep the coverage (art/blender/flora/readme_engine.md).

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/ground_cover_setup.py
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, PROJECT_DIR, log  # noqa: E402

PREFIXES = ("grass_tuft_", "flowers_patch_", "reeds_clump_", "lily_pads_")


def main():
    manifest = json.load(open(os.environ.get("WB_MANIFEST") or os.path.join(PROJECT_DIR, "Content", "Data", "assets.json")))["assets"]
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    changed = 0
    for asset_id in sorted(manifest):
        if not asset_id.startswith(PREFIXES):
            continue
        mesh = unreal.load_asset(manifest[asset_id]["mesh"].split(".")[0])
        if mesh is None:
            log(f"ground cover: {asset_id} is in the manifest but does not load")
            continue
        settings = mesh.get_editor_property("nanite_settings")
        # >>> integration: Unreal 5.8 has no preserve_area property in Python any more (this script raised on it and
        # changed nothing); the setting is shape_preservation = PRESERVE_AREA.
        keep_area = unreal.NaniteShapePreservation.PRESERVE_AREA
        on = settings.get_editor_property("enabled") and settings.get_editor_property("shape_preservation") == keep_area
        log(f"ground cover: {asset_id}: {mesh.get_num_triangles(0)} triangles, Nanite {settings.get_editor_property('enabled')}, shape preservation {settings.get_editor_property('shape_preservation')}")
        if not on:
            settings.set_editor_property("enabled", True)
            settings.set_editor_property("shape_preservation", keep_area)
            # <<< integration
            mesh.set_editor_property("nanite_settings", settings)   # integration: the editor subsystem is None in the headless commandlet; setting the property rebuilds
            EAL.save_loaded_asset(mesh)
            changed += 1
    log(f"GROUND_COVER_SETUP_OK changed {changed}")


main()
