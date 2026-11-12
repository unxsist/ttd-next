"""Everything the game needs under /Game/Generated: materials first, then the imported assets."""
import os
import runpy
import sys

here = os.path.dirname(__file__)
sys.path.append(here)
sys.argv = [sys.argv[0]]
runpy.run_path(os.path.join(here, "build_materials.py"), run_name="__main__")
runpy.run_path(os.path.join(here, "import_assets.py"), run_name="__main__")
