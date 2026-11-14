"""The maglev's review renders from its exported files, without rebuilding it.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/maglev_review.py [-- --shots=wide,far,near,nose,joint,roof,under,dusk] [--samples=48] [--res=1920x1080]
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    sys.path.insert(0, p)
import rs  # noqa: E402
import kit  # noqa: E402
import mstage  # noqa: E402

args = kit.args()
rs.init()
mstage.review(args)
print("MAGLEV_REVIEW done")
