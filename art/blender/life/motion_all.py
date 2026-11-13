"""Rebuilds everything in the life area that moves (docs/art/asset-contract.md, "Animated life"): the people, the animals and
birds, the washing. The static props and the first-pass figures are build_all.py's.

    tools/buildpc/bl.sh life art/blender/life/motion_all.py --noreview [--only=<id prefix>,...] [--strips] [--batch=1]

About 15 minutes with --strips when the GPU is shared. Then, on the build PC's exports: playback.py (reads the files back and films
them), and on the small machine: python3 art/blender/life/docs_motion.py (the review page and the asset log).
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import actors  # noqa: E402
import herd  # noqa: E402
import washing  # noqa: E402

actors.main()
herd.main()
washing.main()
