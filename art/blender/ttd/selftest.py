"""Checks wb.export_asset and wb.gamecam on the build PC:  tools/buildpc/bl.sh foundation art/blender/ttd/selftest.py"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from mathutils import Matrix  # noqa: E402
import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402

lib.reset()
body = shapes.chamfered_box((6.0, 5.0, 3.2), 0.06, name="body", mat="m_plaster")
body.matrix_world = Matrix.Translation((0, 0, 1.5))
roof = shapes.chamfered_box((6.6, 5.6, 0.5), 0.05, name="roof", mat="m_roof")
roof.matrix_world = Matrix.Translation((0, 0, 3.35))
for o in (body, roof):
    shapes.apply_transform(o)
shapes.set_material(body, "m_plaster", (0.86, 0.80, 0.66))
shapes.set_material(roof, "m_roof", (0.62, 0.24, 0.12))
house = shapes.join([body, roof], "selftest_block")
side = wb.export_asset(house, "prop_selftest_block", "prop", footprint_tiles=[1, 1], anchors={"chimney_a": [1.0, 0.5, 3.6]})
assert side["tris"] > 0 and not side["problems"], side
for shot in ("far", "near"):
    wb.gamecam(house, wb.out("selftest", f"selftest_{shot}.jpg"), shot=shot, samples=48)
print("SELFTEST OK")
