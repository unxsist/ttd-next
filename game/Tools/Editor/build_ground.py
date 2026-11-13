"""Rebuilds only the ground's materials: M_Terrain, M_Water, M_GroundCover (wb_ground.py).

For iterating on the land without touching the other masters (an asset import in a second
checkout keeps M_Asset and M_Foliage open; the full build_materials.py cannot run beside it).
Uses the season collection and the newest season function that the last full build made.

  tools/ground/materials.sh        (deletes the three files first, then runs this script on the build PC)
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, MAT, TEXTURE_DIR, log, struct  # noqa: E402
import wb_ground  # noqa: E402


def main():
    world = os.path.join(TEXTURE_DIR, "world")
    index = {e["name"]: e for e in json.load(open(os.path.join(world, "index.json")))["textures"]}
    mpc = unreal.load_asset(f"{MAT}/MPC_Season")
    if mpc is None:
        raise RuntimeError("MPC_Season does not exist yet: run build_materials.py once")
    scalars = list(mpc.get_editor_property("scalar_parameters"))
    if not any(str(p.get_editor_property("parameter_name")) == "GroundPx" for p in scalars):
        scalars.append(struct(unreal.CollectionScalarParameter, parameter_name="GroundPx", default_value=0.0001))
        mpc.set_editor_property("scalar_parameters", scalars)
        EAL.save_loaded_asset(mpc)
        log("MPC_Season: added GroundPx")
    functions = sorted(a.split(".")[0] for a in EAL.list_assets(MAT, recursive=False) if "/MF_SeasonSurface_" in a)
    if not functions:
        raise RuntimeError("no MF_SeasonSurface_* function: run build_materials.py once")
    surface = unreal.load_asset(functions[-1])
    log(f"season function: {functions[-1]}")
    arrays, covers, means = wb_ground.build_terrain_arrays(index, world)
    wb_ground.build_terrain(mpc, surface, arrays, covers, means, os.path.join(TEXTURE_DIR, "..", "weather", "overlays"))
    wb_ground.build_water(mpc, index, world)
    wb_ground.build_ground_cover(mpc, arrays, covers)
    log("BUILD_GROUND_OK")


main()
