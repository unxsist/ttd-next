"""The 1905 cast of actors.py rebuilt to the standard of the era sets (art-people, 2026-11-15): cloth creases, combed hair with
a broken hairline, bags with flat sides, the attribute bakes in numpy, LOD glbs. Same ids, same outfits, same clips.

    tools/buildpc/bl.sh people art/blender/life/cast1905.py --noreview --batch=24 [--only=person_man_a,...]
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402
import figure  # noqa: E402

C.CREASE = 0.38
C.EMIT_NUMPY = True
figure.HAIR_DETAIL = 1.0
figure.BAG_BOX = True

import actors as A  # noqa: E402

for spec in A.CAST:
    spec.setdefault("lods", A.LODS)

if __name__ == "__main__":
    A.main()
