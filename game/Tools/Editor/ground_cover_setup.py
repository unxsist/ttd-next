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
    changed = 0
    for asset_id in sorted(manifest):
        if not asset_id.startswith(PREFIXES):
            continue
        mesh = unreal.load_asset(manifest[asset_id]["mesh"].split(".")[0])
        if mesh is None:
            log(f"ground cover: {asset_id} is in the manifest but does not load")
            continue
        settings = mesh.get_editor_property("nanite_settings")
        # Unreal 5.5 and later: an enum (none, preserve area, voxelize). Before: a flag.
        try:
            on = settings.get_editor_property("shape_preservation") == unreal.NaniteShapePreservation.PRESERVE_AREA
            def turn_on(s):
                s.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
        except Exception:
            on = bool(settings.get_editor_property("preserve_area"))
            def turn_on(s):
                s.set_editor_property("preserve_area", True)
        on = on and settings.get_editor_property("enabled")
        log(f"ground cover: {asset_id}: {mesh.get_num_triangles(0)} triangles in the fallback, Nanite {settings.get_editor_property('enabled')}, preserve area {on}")
        if not on:
            settings.set_editor_property("enabled", True)
            turn_on(settings)
            mesh.set_editor_property("nanite_settings", settings)      # rebuilds the mesh (as the importer does to turn Nanite on)
            EAL.save_loaded_asset(mesh)
            changed += 1
    log(f"GROUND_COVER_SETUP_OK changed {changed}")


main()
