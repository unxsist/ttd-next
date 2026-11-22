"""Small life of look pass 2 (look-b): a gull in flight seen from above, for the flocks that cross the map
(game/Source/Waybill/Private/WbLife.cpp). Wings spread along +-Y (Blender; Unreal -+Y), beak to +X, origin at the
body's middle. The engine flaps the wings in the material (M_LookBird: the further from the body, the more a vertex
moves up and down), so the mesh is one rigid piece with the wings held level.

Usage: tools/buildpc/bl.sh look2b art/blender/look/life.py      -> C:\\ttd\\export\\look\\life_gull.glb
"""
import math
import os
import sys

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tiles"))
import common as C  # noqa: E402

# a gull: white body, pale grey wings with dark tips (sRGB, roughness, metallic)
C.PALETTE["lf_bird"] = ((0.93, 0.93, 0.91), 0.8, 0.0)
WHITE, GREY, TIP = (1.0, 1.0, 1.0), (0.80, 0.82, 0.84), (0.16, 0.16, 0.17)


def ring(x, ry, rz, n=8, z0=0.0):
    return [(x, ry * math.cos(2 * math.pi * k / n), z0 + rz * math.sin(2 * math.pi * k / n)) for k in range(n)]


def gull():
    g = C.Geo()
    # body: a loft of rings from the tail to the beak
    prof = [(-0.22, 0.015, 0.012), (-0.14, 0.045, 0.04), (-0.02, 0.06, 0.055), (0.09, 0.05, 0.05), (0.16, 0.034, 0.036), (0.21, 0.012, 0.012)]
    rings = [[g.vert(p) for p in ring(x, ry, rz)] for x, ry, rz in prof]
    n = len(rings[0])
    for a, b in zip(rings, rings[1:]):
        for k in range(n):
            g.face([a[k], a[(k + 1) % n], b[(k + 1) % n], b[k]], "lf_bird", col=WHITE, smooth=True)
    tip = g.vert((0.26, 0.0, -0.004))          # the beak
    for k in range(n):
        g.face([rings[-1][k], rings[-1][(k + 1) % n], tip], "lf_bird", col=(0.85, 0.7, 0.3), smooth=True)
    tail = g.vert((-0.24, 0.0, 0.0))
    for k in range(n):
        g.face([rings[0][(k + 1) % n], rings[0][k], tail], "lf_bird", col=WHITE, smooth=True)
    # tail fan
    g.poly([(-0.2, -0.05, 0.005), (-0.31, -0.065, 0.0), (-0.32, 0.0, 0.0), (-0.31, 0.065, 0.0), (-0.2, 0.05, 0.005)], "lf_bird", col=WHITE)
    # wings: leading and trailing edge points from the root to the tip (x, y, z), a gull's bend at the wrist
    lead = [(0.07, 0.05, 0.01), (0.09, 0.2, 0.02), (0.08, 0.3, 0.025), (0.02, 0.44, 0.015), (-0.09, 0.58, 0.0)]
    trail = [(-0.09, 0.05, 0.01), (-0.1, 0.2, 0.02), (-0.08, 0.3, 0.025), (-0.07, 0.44, 0.015), (-0.1, 0.565, 0.0)]
    th = 0.008
    for side in (1, -1):
        for i in range(len(lead) - 1):
            col = TIP if lead[i + 1][1] > 0.42 else GREY
            a, b, c, d = lead[i], lead[i + 1], trail[i + 1], trail[i]
            up = [(p[0], side * p[1], p[2] + th) for p in (a, b, c, d)]
            dn = [(p[0], side * p[1], p[2] - th) for p in (d, c, b, a)]
            if side < 0:
                up, dn = up[::-1], dn[::-1]
            g.poly(up, "lf_bird", col=col)
            g.poly(dn, "lf_bird", col=tuple(x * 0.8 for x in col))
    return g


if __name__ == "__main__":
    C.clear_scene()
    C.export_asset(gull().to_object("life_gull"), "life_gull",
                   {"origin": "the body's middle", "span_m": 1.16, "material": "M_LookBird (flaps by world position offset)"}, category="look")
