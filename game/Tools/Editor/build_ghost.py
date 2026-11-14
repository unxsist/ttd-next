"""Builds only the build tools' ghost material (M_WbGhost, rail_materials.build_ghost). Headless:
    .\\Tools\\Pc\\editor-python.ps1 -Script Tools\\Editor\\build_ghost.py"""
import os
import sys

sys.path.append(os.path.dirname(__file__))
from content_lib import log  # noqa: E402
import rail_materials  # noqa: E402

rail_materials.build_ghost()
log("GHOST_OK")
