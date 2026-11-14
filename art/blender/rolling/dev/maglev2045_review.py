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
_views = mstage.views


def views(total):
    """The first maglev's views, aimed at the Swift's 15 m nose and its 38 m lead car."""
    V = _views(total)
    yn = -total / 2
    V["near"] = (V["near"][0], (-0.5, yn + 15.0, 1.6))
    V["nose"] = (V["nose"][0], (-0.2, yn + 8.5, 1.5))
    V["side"] = (dict(shot=(30.0, 70.0, 4.0, 8.0), az=266.0), (-1.7, yn + 14.0, 1.4))
    V["joint"] = (V["joint"][0], (-1.7, yn + 38.0, 1.6))
    V["far"] = (V["far"][0], (0.0, yn + 34.0, 1.2))
    return V


mstage.views = views
mstage.use_set(["maglev_2045_lead_a"] + ["maglev_2045_mid_a"] * n_mid + ["maglev_2045_lead_a_rear"])
rs.init()
mstage.review(args, tag="_2045")
print("MAGLEV2045_REVIEW done")
