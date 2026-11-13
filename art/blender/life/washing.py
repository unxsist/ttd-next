"""Washing on a line, moving in the wind: prop_life_washing_a, a vertex-animated asset (docs/art/asset-contract.md, "Animated life").

    tools/buildpc/bl.sh life art/blender/life/washing.py --noreview [--strips] [--notex]

The washing is the five pieces of the static clothesline (props.washing_parts) with their pegs, as one mesh; it hangs on
prop_life_clothesline_bare (posts, line, prop, basket; props.py) and shares its origin, the middle of the line. No rig: every
vertex knows how far below the line it hangs, and the wind is written straight into the frames. Each piece swings out from the
line with the gusts, late at its hem, with ripples running across it and its bottom corners fluttering; a sheet is heavy and
slow, a small cloth flies. One clip, `wind`, a seamless loop.
"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np  # noqa: E402
import common as C  # noqa: E402
from common import shapes, wb  # noqa: E402
import actors  # noqa: E402
import props  # noqa: E402
import rig  # noqa: E402

AID = "prop_life_washing_a"
N = 180


def wind(V, n=N, seed=5):
    """(n, verts, 3): the washing in every frame of the loop. V: the vertices as built (hanging, a little wind in them)."""
    r = np.random.RandomState(seed)
    P = np.repeat(np.asarray(V, np.float64)[None], n, 0)
    tau = (np.arange(n) / n)[:, None]
    two_pi = 2 * np.pi
    for x, w, h, _paint, _shape in props.WASHING:
        m = np.abs(V[:, 0] - x) < w * 0.56
        top = props.line_sag(x) + 0.012
        rr = np.clip(top - V[m, 2], 0.0, None)[None]                 # how far below the line each vertex hangs
        v = np.clip(rr / h, 0.0, 1.2)
        u = ((V[m, 0] - x) / w + 0.5)[None]
        ph = r.uniform(0, 1, 6)
        light = (0.5 / h) ** 0.5                                     # a small cloth flies, a sheet is heavy
        late = tau - 0.07 * v                                        # the hem follows the top
        gust = 1.0 + 0.35 * np.sin(two_pi * (tau + ph[0]))
        th = light * gust * (0.20 + 0.14 * np.sin(two_pi * (late + ph[1])) + 0.06 * np.sin(two_pi * (3 * late + ph[2])))
        ripple = w * 0.045 * v ** 1.4 * np.sin(two_pi * (4 * tau - 1.4 * u + ph[3])) * light
        corner = w * 0.035 * v ** 2 * (2 * np.abs(u - 0.5)) ** 2 * np.sin(two_pi * (9 * tau + 3 * u + ph[4])) * light
        hang = rr > 0
        P[:, m, 1] = V[m, 1][None] + rr * np.sin(th) + (ripple + corner) * hang
        P[:, m, 2] = np.where(hang, top - rr * np.cos(th), V[m, 2][None])
    return P.astype(np.float32)


def main():
    C.reset()
    low = shapes.join(props.washing_parts(), AID)
    notes = ("Animated (vertex animation): washing on a line, moving in the wind. One mesh; the origin is the middle of the line on the ground and the line runs along X, "
             "as in prop_life_clothesline_bare, which it hangs on. The wind blows towards +Y. The .glb is frame 0 of `wind`; the clip is in <id>_vat_pos.exr / "
             "<id>_vat_nrm.png as the sidecar's vat block says.")
    extra = {"about": "washing on a line: a sheet, a shirt, long johns, a red cloth and a towel", "hangs_on": "prop_life_clothesline_bare"}

    def ready(ob):
        V = shapes.verts_of(ob)
        P = wind(V)
        block = rig.write_vat(ob, [{"name": "wind", "frames": P, "loop": True}], os.path.join(wb.export_dir(), "life"), AID)
        actors.KEEP[AID] = (ob, [("wind", P, True, False)])
        print(f"LIFE clip {AID} wind: {len(P)} frames, {len(V)} vertices, hem travel {float(np.ptp(P[:, :, 1], 0).max()):.3f} m")
        return {"vat": block}

    if "notex" in C.ARGS:
        low.data.materials.clear()
        low.data.materials.append(C.simple_material("m_" + AID, (0.8, 0.8, 0.8), 0.9))
        more = ready(low)
        wb.export_asset(low, AID, "life", notes=notes, ground=False, strict=False, extra={**extra, **more})
    else:
        C.finish(AID, "life", low, None, sculpt=False, tex=512, notes=notes, extra=extra, ground=False, weather=0.2, foot="none", on_ready=ready)
        C.flush()
    C.write_summary("summary_washing.json")
    if "strips" in C.ARGS:
        actors.strips([AID], per_row=6, spacing=5.2, rows=4.0, tall=2.4)


if __name__ == "__main__":
    main()
