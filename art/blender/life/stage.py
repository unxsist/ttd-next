"""The review stage of the life area: real grass on level ground and a low evening sun, at game distance and close.

The shared review camera's plain green plane makes anything look like a toy, so nothing here is judged on it. The ground is
the flora area's review ground (art/blender/flora/scene.py: the photographed grass and earth textures of the shared texture
library, mixed in drifts), levelled so that feet can be read against it.
"""
import os
import sys

import bpy
import numpy as np

from common import shapes, wb

FLORA = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "flora")
_G = {}
# the sun of a spring evening: low, from the west. Close strips are lit from behind the camera's left shoulder, so no figure stands in its neighbour's shadow.
CLOSE = dict(sun_az=250.0, sun_el=22.0)
GAME = dict(sun_az=292.0, sun_el=19.0)


def ground(size=140.0):
    """The ground object (made once per scene)."""
    ob = _G.get("ob")
    try:
        if ob is not None and ob.name in bpy.data.objects:
            return ob
    except ReferenceError:
        pass
    if FLORA not in sys.path:
        sys.path.append(FLORA)
    import scene as flora_scene
    g = flora_scene.ground(size=size, step=0.7, seed=7)
    V = shapes.verts_of(g)
    V[:, 2] *= 0.06                     # as good as level: a foot must not float or sink by more than a few millimetres
    V[:, 2] -= 0.004
    shapes.set_verts(g, V)
    g.name = "_life_stage_ground"
    _G["ob"] = g
    return g


def shoot(objects, path, shot, target, az=225.0, res=(1920, 1080), samples=48, sun=None):
    """One frame through the shared game camera on the stage's ground, neutral colour."""
    g = ground()
    g.hide_render = False
    g.hide_viewport = False
    kw = dict(GAME if sun is None else sun)
    return wb.gamecam(objects, path, shot=shot, az=az, target=target, figure=False, ground=False, look="None", res=res, samples=samples, **kw)
