"""Rebuilds only the master of the animated life (M_Life, wb_life.py). A minute, where build_materials.py takes many;
needs the masters of a full build to exist already (it shares their default textures).

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/life_materials.py
"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import build_materials  # noqa: E402
import wb_life  # noqa: E402
from content_lib import log  # noqa: E402

wb_life.build_life(build_materials.asset_inputs)
log("LIFE_MATERIALS_OK")
