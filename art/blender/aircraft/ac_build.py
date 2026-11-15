"""Builds, weathers and exports the aircraft (C:\\ttd\\export\\aircraft\\), with review renders.

    tools/buildpc/bl.sh aircraft art/blender/aircraft/ac_build.py [--only=aircraft_1966_jet_a] [--noexport] [--norender] [--samples=64]
    blender -b --factory-startup --python art/blender/aircraft/ac_build.py -- --local --only=aircraft_1966_jet_a     (small machine shape check)
"""
import math
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)

import bpy  # noqa: E402
from mathutils import Matrix, Vector  # noqa: E402

import ac_kit as K  # noqa: E402
import ac_types as T  # noqa: E402
import rs  # noqa: E402
from lib import shapes  # noqa: E402

CATEGORY = "aircraft"


def args():
    a = {}
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for s in argv:
        if s.startswith("--"):
            k, _, v = s[2:].partition("=")
            a[k] = v if v else True
    return a


def assemble(B):
    """Joins the body, makes the part meshes with their pivots at the origin; applies the ground attitude."""
    body = rs.join(B.body, B.id, "body")
    parts = {}
    for mid, (objs, pivot, entry) in B.parts.items():
        ob = rs.join(objs, mid, entry.get("kind", "part")) if objs else None
        parts[mid] = (ob, Vector(pivot), entry)
    for mid, (ob, pv, e) in list(parts.items()):       # a shared mesh used again elsewhere: a linked copy for the review scene
        if ob is None:
            src, spv, _ = parts[e["mesh"]]
            d = shapes.duplicate(src, mid.replace("#", "_"))
            rs.xf(d, Matrix.Translation(pv - spv))
            e["_review_copy"] = d.name
    return body, parts


def main():
    a = args()
    only = a.get("only")
    ids = only.split(",") if only else list(T.TYPES)
    for aid in ids:
        t0 = time.time()
        K.init()
        B = T.TYPES[aid](aid)
        body, parts = assemble(B)
        print(f"{aid}: body {shapes.tri_count(body)} tris; parts " + ", ".join(f"{m} {shapes.tri_count(o)}" for m, (o, _, _) in parts.items() if o))
        if a.get("local"):
            out = os.environ.get("AC_LOCAL_OUT", "/tmp")
            os.makedirs(out, exist_ok=True)
            views = a.get("views", "q,side,top,front").split(",")
            for o, _, e in parts.values():
                if o and e["kind"] == "rotor_disc":
                    o.hide_render = True
            from ac_export import glass_opaque
            glass_opaque()
            from ac_local import local_shot
            local_shot(aid, [body] + [o for o, _, e in parts.values() if o and e["kind"] != "rotor_disc"] + [bpy.data.objects[e["_review_copy"]] for o, _, e in parts.values()
                       if "_review_copy" in e and e["kind"] != "rotor_disc"], out, views, int(a.get("samples", 10)))
            continue
        import ac_export
        ac_export.finish(B, body, parts, a)
        if not a.get("norender"):
            ac_export.review(B, body, parts, a, shots=a.get("shots", "far,near,low").split(","))
        print(f"{aid}: done in {time.time() - t0:.0f} s")


if __name__ == "__main__":
    main()
