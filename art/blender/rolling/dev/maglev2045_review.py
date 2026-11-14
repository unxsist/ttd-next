"""The Swift (2045) from its exported files on the guideway, the same views as the first maglev's review.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/maglev2045_review.py [-- --shots=wide,far,near,nose,joint,roof,dusk] [--samples=48]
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
n_mid = int(args.get("mids", 2))
mstage.use_set(["maglev_2045_lead_a"] + ["maglev_2045_mid_a"] * n_mid + ["maglev_2045_lead_a_rear"])
rs.init()
mstage.review(args, tag="_2045")
print("MAGLEV2045_REVIEW done")
