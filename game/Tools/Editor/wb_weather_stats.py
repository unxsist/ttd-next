"""Logs what the weathering costs in the asset masters: pixel shader instructions and texture samples.

  tools/buildpc/ue-editor-python.sh --no-build --gpu game/Tools/Editor/wb_weather_stats.py

Needs the real renderer (--gpu): the numbers come from the compiled shaders. The same masters are
measured with the weathering compiled out (a copy whose function call is bypassed is not possible
headless, so the comparison is against the numbers recorded before the layer existed, in
docs/review/ue-weather/README.md).
"""
import os
import sys
import time

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import MAT, MEL, log  # noqa: E402

for name in ("M_Asset", "M_AssetNoSnow", "M_AssetBend", "M_Glass", "M_Emit", "M_Foliage", "M_Terrain"):
    mat = unreal.load_asset(f"{MAT}/{name}")
    if mat is None:
        log(f"WX_STATS {name}: not built")
        continue
    MEL.recompile_material(mat)
    stats = None
    for _ in range(120):          # shaders compile in the background
        stats = MEL.get_statistics(mat)
        if stats.get_editor_property("num_pixel_shader_instructions") > 0:
            break
        time.sleep(1.0)
        unreal.SystemLibrary.execute_console_command(None, "")
    props = {p: stats.get_editor_property(p) for p in ("num_pixel_shader_instructions", "num_vertex_shader_instructions", "num_samplers",
                                                       "num_pixel_texture_samples", "num_vertex_texture_samples", "num_virtual_texture_samples")}
    log(f"WX_STATS {name}: {props}")
log("WX_STATS_DONE")
