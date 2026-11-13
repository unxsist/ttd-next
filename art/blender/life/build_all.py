"""Rebuilds everything the life area owns, from scratch: people, animals, props (with their wheelsets), then the review
renders: the per-asset contact frames (sheets.py) and the family shots (scenes.py).

    tools/buildpc/bl.sh life art/blender/life/build_all.py --noreview [--only=<id prefix>,...] [--skip=people,animals,props,sheets,scenes] [--batch=8]

--noreview is the normal way to run it: assets are then finished in batches whose bakes share one turn at the build PC's GPU
(about 20 minutes for all 81 meshes when the GPU is busy), and the review renders come from sheets.py and scenes.py.
Without it every asset is baked and rendered far and near on its own, which queues for the GPU twelve times per asset.
Exports go to %TTD_EXPORT%/life and /prop; renders and summary.json come back under art/out/life/.
Then, on the small machine: python3 art/blender/life/docs.py  (review tiles, README, asset log).

Since 2026-11-13 the people and animals move and are built by motion_all.py (actors.py, herd.py, washing.py) under the same
ids. This script therefore builds the props, and of the first-pass figures only the retired pose sets the map may still name
(person_walk_*, animal_horse_b_*, animal_bird_a_*); see the note below at `first-pass`.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import animals  # noqa: E402
import people  # noqa: E402
import props  # noqa: E402
import scenes  # noqa: E402
import sheets  # noqa: E402

skip = C.ARGS.get("skip", "").split(",")
if C.guard_animated():
    # Everything alive is animated now and built by motion_all.py under the ids the first pass used. Building the static figures and
    # animals again would overwrite those exports, so they are left alone, and so are the first-pass review renders that need them.
    # --first-pass brings the old behaviour back (for the record only: never export it over the animated assets).
    skip += ["sheets", "scenes"]
for name, mod in (("people", people), ("animals", animals), ("props", props)):
    if name not in skip:
        mod.main()
if "only" not in C.ARGS:
    if "sheets" not in skip:
        sheets.main()
    if "scenes" not in skip:
        scenes.main()
