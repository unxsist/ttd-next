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


BIND_LINE = 0.80        # the line as sculpted: it stands on from the rod's tip (hung down the rod it would be one piece with it); a clip strings it to the float
WATER_BELOW = 0.30      # the water an angler fishes lies this far below his feet


def rod(F, ctx):
    """A fishing rod: three metres of cane, with its line and a float. In the bind pose the line stands on above the tip; in a clip line_after
    strings it from the tip to the float on the water (bone "line": give the figure bones=["tool", "line"])."""
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.0), o + (0, 0, 1.6), 0.014, 0.011, "wood_pale")
    F.cap(o + (0, 0, 1.6), o + (0, 0, 3.1), 0.011, 0.007, "wood")
    tip = o + np.array([0.0, 0.0, 3.1])
    fl = tip + np.array([0.0, 0.0, BIND_LINE])
    F.skin = "line"
    F.cap(tip + np.array([0.0, 0.0, 0.02]), fl + np.array([0.0, 0.0, 0.09]), 0.008, 0.008, "grey")         # the line, and a little of it under the water

    def float_paint(P, z0=float(fl[2])):
        from common import INDEX
        return np.where(P[:, 2] < z0 - 0.006, INDEX["red"], INDEX["paint_white"]).astype(np.int32)           # the end towards the rod is the top
    F.ell(fl - np.array([0.0, 0.0, 0.012]), (0.019, 0.019, 0.036), float_paint)
    _joints(ctx, tool_low=o + (0, 0, 0.14), tool_top=o + (0, 0, 0.46), tool_tip=tip, line_float=fl)


def line_after(P, clip, ctx):
    """The angler's line in a clip: from the rod's tip, wherever the rod is, to the float, which lies on the water WATER_BELOW metres below his
    feet, out in front where the rod points, bobbing and drifting a little and drawn in when the tip is lifted."""
    bones = ctx["bones"]
    if "line" not in bones:
        return P
    m = np.flatnonzero(ctx["W"][:, bones.index("line")] > 0.5)
    if len(m) == 0:
        return P
    J, V, T = ctx["R"].J, ctx["V"], ctx["T"]
    n = len(P)
    tip_b, fl_b = J["tool_tip"], J["line_float"]
    ln = float(np.linalg.norm(fl_b - tip_b))
    ax = (fl_b - tip_b) / ln
    b = V[m].astype(np.float64)
    u = ((b - tip_b[None, :]) @ ax) / ln                                 # 0 at the tip, 1 at the float, more under the water
    off = b - (tip_b[None, :] + np.outer(u * ln, ax))                    # each vertex's place across the line (and across the float)
    tips = np.array([T[f]["tool"][0] @ tip_b + T[f]["tool"][1] for f in range(n)])
    lows = np.array([T[f]["tool"][0] @ J["tool_low"] + T[f]["tool"][1] for f in range(n)])
    mean = tips.mean(0)
    fwd = mean[:2] - lows.mean(0)[:2]
    fwd = fwd / max(np.linalg.norm(fwd), 1e-6)
    f0 = np.array([mean[0] + fwd[0] * 0.55, mean[1] + fwd[1] * 0.55, -WATER_BELOW])
    out = np.array(P, np.float32, copy=True)
    uu = np.clip(u, 0.0, 1.0)
    for f in range(n):
        tau = 2 * np.pi * f / n
        fl = f0 + np.array([0.02 * np.sin(tau + 1.0), 0.02 * np.sin(2 * tau), 0.006 * np.sin(5 * tau)]) + np.append((tips[f, :2] - mean[:2]) * 0.35, 0.0)
        c = tips[f][None, :] + np.outer(uu, fl - tips[f])
        c[:, 2] -= np.maximum(u - 1.0, 0.0) * ln                           # under the float it goes straight down
        out[f, m] = (c + off).astype(np.float32)
    return out


def flag(F, ctx):
    """The guard's green flag on its stick."""
    F.skin = "tool"
    o = AT
    F.cap(o + (0, 0, 0.55), o + (0, 0, 1.22), 0.012, 0.011, "wood_pale")
    c = o + np.array([0.16, 0.0, 1.085])

    def cloth(Q):
        yy = Q[:, 1] - 0.022 * np.sin(Q[:, 0] * 22.0 + 1.0) - 0.012 * np.sin(Q[:, 2] * 18.0)
        return np.maximum(np.maximum(np.abs(Q[:, 0]) - 0.16, np.abs(Q[:, 2]) - 0.12), np.abs(yy) - 0.009) * 0.8
    F.soft = ("flag", lambda P: np.clip((P[:, 0] - o[0]) / 0.32, 0.0, 1.0))            # cloth: fixed along the stick, free at the fly
    F.local(cloth, (-0.2, -0.2, -0.2), (0.2, 0.2, 0.2), "flag_green", frame=Frame((0, 0, 0), c, np.eye(3)))
    F.soft = None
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


def flag_wind(P, clip, ctx):
    """The guard's flag is cloth. It hangs: every thread of it droops from the stick towards the ground, nearly limp while the stick is still
    and flying out more the faster the stick is swung; and a ripple runs from the stick out to the fly. (cloth.follow then makes the fly late.)"""
    m = np.flatnonzero(ctx["group"] == "flag")
    if len(m) == 0:
        return P
    J, V, T, k = ctx["R"].J, ctx["V"], ctx["T"], ctx["k"]
    s = ctx["soft"][m].astype(np.float64)
    n = len(P)
    a_, b_ = J["tool_low"], J["tool_tip"]
    ax = (b_ - a_) / np.linalg.norm(b_ - a_)
    along = (V[m] - a_[None, :]) @ ax                                   # where on the stick each vertex's thread is tied
    root_b = a_[None, :] + np.outer(along, ax)
    cyc = max(2, round(n / 30.0 * 1.6))
    Rs = [T[f]["tool"][0] for f in range(n)]
    loop = bool(clip.get("loop", True))
    out = np.array(P, np.float32, copy=True)
    for f in range(n):
        R, t = T[f]["tool"]
        g = (f + 1) % n if loop else min(f + 1, n - 1)
        turn = np.arccos(np.clip((np.trace(Rs[f].T @ Rs[g]) - 1.0) / 2.0, -1.0, 1.0)) * 30.0              # radians a second
        limp = 0.82 - 0.6 * min(1.0, turn / 2.5)
        root = root_b @ R.T + t
        d = out[f, m].astype(np.float64) - root
        ln = np.maximum(np.linalg.norm(d, axis=1), 1e-6)
        way = d / ln[:, None] * (1.0 - limp) + np.array([0.0, 0.0, -1.0]) * limp
        way /= np.maximum(np.linalg.norm(way, axis=1), 1e-6)[:, None]
        nrm = R @ np.array([0.0, 1.0, 0.0])
        ripple = 0.03 * k * s * np.sin(2 * np.pi * (cyc * f / n - 1.5 * s))
        out[f, m] = (root + way * ln[:, None] + nrm[None, :] * ripple[:, None]).astype(np.float32)
    return out
