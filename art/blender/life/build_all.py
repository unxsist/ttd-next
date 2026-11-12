"""Rebuilds everything the life area owns, from scratch: people, animals, props (with their wheelsets) and the family shots.

    tools/buildpc/bl.sh life art/blender/life/build_all.py [--noreview] [--only=<id prefix>,...] [--skip=scenes,people,...]

About 20 minutes with the review renders, 6 without. Exports go to %TTD_EXPORT%/life and /prop; review renders and
summary.json come back under art/out/life/.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import animals  # noqa: E402
import people  # noqa: E402
import props  # noqa: E402
import scenes  # noqa: E402

skip = C.ARGS.get("skip", "").split(",")
for name, mod in (("people", people), ("animals", animals), ("props", props)):
    if name not in skip:
        mod.main()
if "scenes" not in skip and "only" not in C.ARGS:
    scenes.main()
