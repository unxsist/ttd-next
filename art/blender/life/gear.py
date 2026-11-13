"""Things people hold and work with, sculpted as parts of the figure and moved by their own bone ("tool"): the hands reach
to its grips. Each function is an `extra_parts` entry for figure.build_person: fn(F, ctx) adds SDF parts tagged with the
bone and puts the grip points (figure standard coordinates) in ctx["info"]["extra_joints"].

In the bind pose a tool stands upright on the ground to the right of the figure, clear of the body.
"""
import numpy as np

from common import Frame, rx, ry, rz, sdf

AT = np.array([-0.62, -0.30, 0.0])        # where a tool stands in the bind pose


def _joints(ctx, **pts):
    ctx["info"].setdefault("extra_joints", {}).update({k: np.asarray(v, float) for k, v in pts.items()})


def shovel(F, ctx):
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.30), o + (0, 0, 1.28), 0.019, 0.017, "wood_pale")
    F.cap(o + (-0.06, 0, 1.30), o + (0.06, 0, 1.30), 0.017, 0.017, "wood_pale")          # the T grip
    F.box(o + (0, -0.012, 0.16), (0.105, 0.012, 0.16), 0.008, "iron", R=rx(8))
    F.cap(o + (0, 0, 0.26), o + (0, 0, 0.36), 0.026, 0.021, "iron")
    _joints(ctx, tool_low=o + (0, 0, 0.72), tool_top=o + (0, 0, 1.24), tool_tip=o + (0, 0, 0.02), tool_axis=o + (0, 0, 1.72))


def hoe(F, ctx):
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.04), o + (0, 0, 1.45), 0.018, 0.016, "wood_pale")
    F.box(o + (0, -0.075, 0.035), (0.085, 0.085, 0.009), 0.005, "iron", R=rx(-14))
    F.cap(o + (0, 0, 0.02), o + (0, 0, 0.10), 0.024, 0.02, "iron")
    _joints(ctx, tool_low=o + (0, 0, 0.78), tool_top=o + (0, 0, 1.30), tool_tip=o + (0, -0.12, 0.02), tool_axis=o + (0, 0, 1.78))


def scythe(F, ctx):
    """A scythe, sculpted as it is held at the middle of a stroke: the blade flat on the ground ahead, the snath rising back to the hands.
    The mower turns it about himself; it needs no other motion."""
    F.skin = "tool"
    heel, top = np.array([-0.15, -0.85, 0.05]), np.array([0.22, -0.02, 1.25])
    F.cap(heel, top, 0.019, 0.016, "wood_pale")
    lo, hi = heel + (top - heel) * 0.62, heel + (top - heel) * 0.92
    gl, gh = np.array([-0.08, -0.36, 0.80]), np.array([0.25, -0.12, 1.15])
    F.cap(lo, gl + (gl - lo) * 0.3, 0.014, 0.014, "wood_pale")
    F.cap(hi, gh + (gh - hi) * 0.3, 0.014, 0.014, "wood_pale")
    pts = [heel + np.array([0.0, 0.0, -0.02]), heel + np.array([0.20, -0.10, -0.02]), heel + np.array([0.42, -0.15, -0.02]), heel + np.array([0.62, -0.14, -0.02]),
           heel + np.array([0.78, -0.08, -0.02])]
    for i in range(4):
        F.cap(pts[i], pts[i + 1], 0.017 - i * 0.002, 0.015 - i * 0.002, "steel")
    _joints(ctx, tool_low=gl, tool_top=gh, tool_tip=pts[-1])


def rod(F, ctx):
    """A fishing rod: three metres of cane, a float line too thin to sculpt."""
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.0), o + (0, 0, 1.6), 0.014, 0.011, "wood_pale")
    F.cap(o + (0, 0, 1.6), o + (0, 0, 3.1), 0.011, 0.007, "wood")
    _joints(ctx, tool_low=o + (0, 0, 0.14), tool_top=o + (0, 0, 0.46), tool_tip=o + (0, 0, 3.1))


def flag(F, ctx):
    """The guard's green flag on its stick."""
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.55), o + (0, 0, 1.22), 0.012, 0.011, "wood_pale")
    c = o + np.array([0.16, 0.0, 1.085])

    def cloth(Q):
        yy = Q[:, 1] - 0.022 * np.sin(Q[:, 0] * 22.0 + 1.0) - 0.012 * np.sin(Q[:, 2] * 18.0)
        return np.maximum(np.maximum(np.abs(Q[:, 0]) - 0.16, np.abs(Q[:, 2]) - 0.12), np.abs(yy) - 0.009) * 0.8
    F.local(cloth, (-0.2, -0.2, -0.2), (0.2, 0.2, 0.2), "flag_green", frame=Frame((0, 0, 0), c, np.eye(3)))
    _joints(ctx, tool_low=o + (0, 0, 0.62), tool_top=o + (0, 0, 0.74), tool_tip=o + (0, 0, 1.22), tool_axis=o + (0, 0, 1.62))


def hammer_and_anvil(F, ctx):
    """A smith's hand hammer (bone "tool") and the anvil on its block (bone "anvil", which never moves) in front of him."""
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.60), o + (0, 0, 0.95), 0.016, 0.014, "wood_pale")
    F.box(o + (0, 0, 0.965), (0.030, 0.062, 0.030), 0.006, "iron")
    _joints(ctx, tool_low=o + (0, 0, 0.66), tool_top=o + (0, 0, 0.74), tool_tip=o + (0, -0.05, 0.965), tool_axis=o + (0, 0, 1.66))
    F.skin = "anvil"
    a = np.array([0.0, -0.62, 0.0])
    F.cap(a + (0, 0, 0.0), a + (0, 0, 0.50), 0.20, 0.185, "wood_dark")                    # the elm block
    F.box(a + (0, 0, 0.555), (0.085, 0.13, 0.05), 0.012, "iron")
    F.box(a + (0, 0, 0.665), (0.065, 0.21, 0.058), 0.012, "iron")
    F.cap(a + (0, -0.20, 0.675), a + (0, -0.40, 0.69), 0.05, 0.012, "iron")               # the horn
    F.box(a + (0.0, 0.03, 0.735), (0.012, 0.13, 0.012), 0.004, "copper")                  # the work, glowing dull
    _joints(ctx, anvil_face=a + (0, 0.02, 0.735), work_end=a + (0.0, 0.17, 0.74))
