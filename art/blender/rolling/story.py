"""The story a generic weathering layer cannot tell, written into vertex colour (second pass).

Two tools, both working on the vertices a piece already has (fit.densify / fit.cuts / fit.refine give it enough):

    mark(ob, fn, tint)       a dark or tinted deposit: soot, oil, coal dust, a water stain, a repainted sheet. The vertex colour
                             is multiplied by lerp(1, tint, amount), so it can only darken or tint.
    deposit(ob, fn, colour)  a pale deposit on darker paint: limescale, ash, dried water, chalk. Multiplying cannot lighten, so the
                             faces it covers move to the pale slot `m_paint_scale`, and their vertex colour takes that slot down to
                             the deposit's colour, or all the way down to the paint's own colour where there is no deposit: the
                             edge of a stain is a blend, not an outline. Deposits are matt, which is right (weathering.md, rule 5).

fn(P, N) -> amount 0..1 per vertex (P positions (n, 3), N normals). The amounts are kept as float attributes (st_r, st_g, st_b =
one minus the multiplier) and multiplied into "Color" by kit.weather() after the occlusion bake.

The patterns come from the shape of the thing (where the valve is, which way is down) broken up by the shared GPT image
overlays (C:\\ttd\\weather\\overlays), sampled at the vertices: nothing is painted freehand.
"""
import math
import os

import bmesh
import bpy
import numpy as np

import rs
import standards as S

OVERLAYS = os.path.join(os.environ.get("TTD_WEATHER") or r"C:\ttd\weather", "overlays")
_ov = {}


def overlay(name):
    """A weathering overlay mask as a 2D array, row 0 at the BOTTOM of the image (v up), values 0..1 (1 = the effect)."""
    if name not in _ov:
        im = bpy.data.images.load(os.path.join(OVERLAYS, name, "mask.png"), check_existing=True)
        w, h = im.size
        px = np.empty(w * h * 4, np.float32)
        im.pixels.foreach_get(px)
        _ov[name] = px.reshape(h, w, 4)[..., 0].copy()
    return _ov[name]


def sample(name, u, v, wrap_v=True):
    """Bilinear sample of an overlay at uv (arrays); u wraps, v wraps or clamps."""
    a = overlay(name)
    h, w = a.shape
    x = (np.asarray(u, np.float64) % 1.0) * w - 0.5
    y = ((np.asarray(v, np.float64) % 1.0) if wrap_v else np.clip(v, 0.002, 0.998)) * h - 0.5
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - x0, y - y0
    x1 = (x0 + 1) % w
    x0 %= w
    y1 = np.clip(y0 + 1, 0, h - 1) if not wrap_v else (y0 + 1) % h
    y0 = np.clip(y0, 0, h - 1) if not wrap_v else y0 % h
    return (a[y0, x0] * (1 - fx) + a[y0, x1] * fx) * (1 - fy) + (a[y1, x0] * (1 - fx) + a[y1, x1] * fx) * fy


def ss(a, b, x):
    t = np.clip((np.asarray(x, np.float64) - a) / (b - a), 0.0, 1.0)
    return t * t * (3 - 2 * t)


def _pn(ob):
    me = ob.data
    n = len(me.vertices)
    P = np.empty(n * 3, np.float32)
    N = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", P)
    me.vertex_normals.foreach_get("vector", N)
    return P.reshape(-1, 3).astype(np.float64), N.reshape(-1, 3).astype(np.float64)


def _get(ob):
    me = ob.data
    n = len(me.vertices)
    out = np.zeros((n, 3), np.float32)
    for i, k in enumerate(("st_r", "st_g", "st_b")):
        a = me.attributes.get(k)
        if a is not None:
            v = np.empty(n, np.float32)
            a.data.foreach_get("value", v)
            out[:, i] = v
    return out


def _set(ob, st):
    me = ob.data
    for i, k in enumerate(("st_r", "st_g", "st_b")):
        a = me.attributes.get(k) or me.attributes.new(k, "FLOAT", "POINT")
        a.data.foreach_set("value", np.ascontiguousarray(st[:, i], np.float32))
    me.update()


def mark(ob, fn, tint=(0.1, 0.1, 0.1)):
    """Multiplies the piece's colour by lerp(1, tint, fn(P, N)) at every vertex."""
    P, N = _pn(ob)
    m = np.clip(fn(P, N), 0.0, 1.0)[:, None]
    st = _get(ob)
    mult = (1.0 - st) * (1.0 + (np.asarray(tint, np.float64)[None, :] - 1.0) * m)
    _set(ob, (1.0 - mult).astype(np.float32))
    return ob


def deposit(ob, fn, colour=(0.60, 0.585, 0.54), thr=0.22, slot="m_paint_scale", skip=("emit_", "glass_", "m_brass", "m_copper", "nosnow_steel")):
    """Lays a pale deposit of `colour` (linear RGB, not brighter than the slot's own colour) where fn(P, N) is above thr."""
    me = ob.data
    P, N = _pn(ob)
    m = np.clip(fn(P, N), 0.0, 1.0)
    if float(m.max(initial=0.0)) <= thr:
        return ob
    names = [mm.name if mm else "" for mm in me.materials]
    if slot not in names:
        me.materials.append(rs.material(slot))
        names.append(slot)
    idx = names.index(slot)
    bm = bmesh.new()
    bm.from_mesh(me)
    lay = bm.faces.layers.int.get("dep_under") or bm.faces.layers.int.new("dep_under")
    sel = []
    for f in bm.faces:
        if f.material_index == idx or names[f.material_index].startswith(skip):
            continue
        if sum(m[v.index] for v in f.verts) / len(f.verts) > thr:
            sel.append(f)
    if not sel:
        bm.free()
        return ob
    selset = set(sel)
    edges = [e for e in {e for f in sel for e in f.edges} if any(g not in selset for g in e.link_faces)]
    for f in sel:
        f[lay] = f.material_index + 1
        f.material_index = idx
    if edges:
        bmesh.ops.split_edges(bm, edges=edges)
    bm.to_mesh(me)
    bm.free()
    me.update()
    # the vertices of the covered faces: their colour is the deposit over the paint below, as a share of the slot's own colour
    P, N = _pn(ob)
    m = np.clip(fn(P, N), 0.0, 1.0)
    n = len(me.vertices)
    npoly = len(me.polygons)
    under = np.empty(npoly, np.int32)
    me.attributes["dep_under"].data.foreach_get("value", under)
    mi = np.empty(npoly, np.int32)
    me.polygons.foreach_get("material_index", mi)
    ls = np.empty(npoly, np.int32)
    lt = np.empty(npoly, np.int32)
    me.polygons.foreach_get("loop_start", ls)
    me.polygons.foreach_get("loop_total", lt)
    lv = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", lv)
    D = np.asarray(S.MATERIALS[slot][0], np.float64)
    U = np.zeros((n, 3))
    cnt = np.zeros(n)
    for p in np.nonzero((mi == idx) & (under > 0))[0]:
        vs = lv[ls[p]:ls[p] + lt[p]]
        U[vs] += np.asarray(S.MATERIALS.get(names[under[p] - 1], (D,))[0], np.float64)
        cnt[vs] += 1
    on = cnt > 0
    U[on] /= cnt[on][:, None]
    st = _get(ob)
    done = np.zeros(n, bool)
    a = me.attributes.get("dep_done")
    if a is not None:
        d = np.empty(n, np.float32)
        a.data.foreach_get("value", d)
        done = d > 0.5
    new = on & ~done
    below = U * (1.0 - st)                                   # the paint with whatever was marked on it before
    T = below * (1.0 - m[:, None]) + np.asarray(colour, np.float64)[None, :] * m[:, None]
    st[new] = (1.0 - np.clip(T[new] / D[None, :], 0.0, 1.0)).astype(np.float32)
    again = on & done                                        # a second deposit over the first: blend toward the new colour
    cur = (1.0 - st[again]) * D[None, :]
    st[again] = (1.0 - np.clip((cur * (1.0 - m[again][:, None]) + np.asarray(colour)[None, :] * m[again][:, None]) / D[None, :], 0.0, 1.0)).astype(np.float32)
    _set(ob, st)
    a = me.attributes.get("dep_done") or me.attributes.new("dep_done", "FLOAT", "POINT")
    a.data.foreach_set("value", (done | on).astype(np.float32))
    me.update()
    return ob


def bake_into_colour(ob):
    """Multiplies the marks into the "Color" attribute (called by kit.weather after the occlusion bake)."""
    me = ob.data
    if "st_r" not in me.attributes or "Color" not in me.color_attributes:
        return False
    st = _get(ob)
    if not st.any():
        return False
    n = len(me.vertices)
    col = np.empty(n * 4, np.float32)
    ca = me.color_attributes["Color"]
    ca.data.foreach_get("color", col)
    col = col.reshape(-1, 4)
    col[:, :3] *= (1.0 - st)
    ca.data.foreach_set("color", col.ravel())
    me.update()
    return True


# ---------------------------------------------------------------- the shapes stains take

def run_down_round(src_y, a_src, R, zc, sign=1, length=0.6, width=0.02, spread=0.035, seed=0, flat_below=None, strength=1.0):
    """A run of water (limescale, a leak) down a boiler of radius R about (z = zc), starting at angle a_src (degrees from
    horizontal, on the side `sign`) at y = src_y. It widens a little as it goes, wanders, breaks into threads and fades.
    flat_below: on a firebox the wrapper goes straight down below this angle."""
    a0 = math.radians(a_src)

    def fn(P, N):
        x, z = P[:, 0] * sign, P[:, 2] - zc
        ang = np.arctan2(z, np.maximum(x, 1e-6))
        d = (a0 - ang) * R                                   # metres down the surface from the source
        if flat_below is not None:
            ab = math.radians(flat_below)
            d = np.where(ang < ab, (a0 - ab) * R + (R * math.sin(ab) - z), d)
        near = np.abs(np.hypot(x, z) - R) < 0.06
        near |= (np.abs(x - R * math.cos(math.radians(flat_below or 0.0))) < 0.06) if flat_below is not None else False
        t = P[:, 1] - src_y + 0.012 * np.sin(d * 9.0 + seed) * np.clip(d / 0.3, 0, 1)
        w = width + spread * np.clip(d / length, 0, 1)
        env = np.exp(-(t / w) ** 2) * ss(-0.01, 0.03, d) * (1.0 - ss(length * 0.55, length, d))
        thread = 0.25 + 1.6 * sample("streaks_rain", (P[:, 1] + seed * 0.37) / 2.0, 1.0 - np.clip(d, 0.0, 1.9) / 2.0, wrap_v=False)
        speck = 0.55 + 0.9 * sample("dust_speckle", P[:, 1] * 1.3 + seed * 0.21, d * 1.3)
        return np.clip(strength * env * thread * speck, 0.0, 1.0) * near * (x > 0)
    return fn


def run_down_flat(src, z_src, length=0.6, width=0.03, spread=0.05, seed=0, strength=1.0, lateral=1, sign=None):
    """A run straight down a vertical sheet from (lateral coordinate = src, z = z_src). lateral: 1 for a side sheet (the run's
    place is a y), 0 for an end sheet (an x). sign: only on the +1 or -1 side of the vehicle."""
    nax = 0 if lateral == 1 else 1

    def fn(P, N):
        d = z_src - P[:, 2]
        t = P[:, lateral] - src + (0.022 * np.sin(d * 5.3 + seed * 1.7) + 0.009 * np.sin(d * 17.0 + seed)) * np.clip(d / 0.25, 0, 1)
        w = width + spread * np.clip(d / length, 0, 1)
        env = np.exp(-(t / w) ** 2) * ss(-0.01, 0.03, d) * (1.0 - ss(length * 0.5, length, d))
        thread = 0.25 + 1.6 * sample("streaks_rain", (P[:, lateral] + seed * 0.37) / 2.0, 1.0 - np.clip(d, 0.0, 1.9) / 2.0, wrap_v=False)
        speck = 0.55 + 0.9 * sample("dust_speckle", P[:, lateral] * 1.3 + seed * 0.21, d * 1.3)
        side = (np.abs(N[:, nax]) > 0.6)
        if sign is not None:
            side &= (P[:, nax] * sign > 0)
        return np.clip(strength * env * thread * speck, 0.0, 1.0) * side
    return fn


def wash(z_top, z_bot, overlay_name="water_stain", scale=1.5, seed=0, lateral=1, strength=1.0, sign=None):
    """A broad stain on a vertical sheet between two heights, strongest at the top, broken up by an overlay and by rain
    streaks: where water has sheeted down and dried."""
    nax = 0 if lateral == 1 else 1

    def fn(P, N):
        f = np.clip((z_top - P[:, 2]) / max(z_top - z_bot, 1e-6), 0.0, 1.0)
        tex = sample(overlay_name, P[:, lateral] / scale + seed * 0.17, P[:, 2] / scale + seed * 0.31)
        st = sample("streaks_rain", (P[:, lateral] + seed * 0.41) / 2.0, 1.0 - f * 0.8, wrap_v=False)
        side = (np.abs(N[:, nax]) > 0.6) & (P[:, 2] <= z_top) & (P[:, 2] >= z_bot)
        if sign is not None:
            side &= (P[:, nax] * sign > 0)
        return np.clip(strength * (1.0 - 0.75 * f) * (0.15 + 1.2 * tex + 1.0 * st), 0.0, 1.0) * side
    return fn


def patch(centre, radius, overlay_name="soot", scale=1.0, seed=0, up_only=True, power=1.3, base=0.25):
    """A soft-edged blot on (mostly) upward faces round `centre`, broken up by an overlay."""
    c = np.asarray(centre, np.float64)

    def fn(P, N):
        d = np.linalg.norm((P - c) / np.asarray(radius if hasattr(radius, "__len__") else (radius,) * 3), axis=1)
        env = np.clip(1.0 - d, 0.0, 1.0) ** power
        tex = base + (1.0 - base) * 1.5 * sample(overlay_name, P[:, 0] / scale + seed * 0.13, P[:, 1] / scale + seed * 0.29)
        up = np.clip(N[:, 2], 0.0, 1.0) if up_only else 1.0
        return env * np.clip(tex, 0.0, 1.0) * up
    return fn


def oil_running_gear(meshes, wheel_r=0.5, rod_eyes=None, tint=(0.30, 0.26, 0.20)):
    """Oil where running gear is oiled: round the axle ends and crank pins of every wheelset, at the eyes of every rod.
    rod_eyes: {text in the mesh id: [y of each eye]} for rods (their first eye is at y = 0)."""
    for mid, ob in meshes.items():
        if "driver" in mid or "wheelset" in mid:
            def fn(P, N):
                r = np.hypot(P[:, 1], P[:, 2])
                hub = 1.0 - ss(0.10, 0.10 + 0.22 * wheel_r, r)
                tex = 0.35 + 1.1 * sample("oil_grease", P[:, 1] * 1.3, P[:, 2] * 1.3)
                return np.clip(hub * tex, 0, 1) * (np.abs(P[:, 0]) > 0.69)
            mark(ob, fn, tint)
        else:
            eyes = next((v for k, v in (rod_eyes or {}).items() if k in mid), None)
            if eyes:
                def fn(P, N, eyes=eyes):
                    d = np.min(np.stack([np.hypot(P[:, 1] - e, P[:, 2]) for e in eyes], 0), 0)
                    tex = 0.3 + 1.2 * sample("oil_grease", P[:, 1] * 1.7, P[:, 2] * 1.7 + 0.3)
                    return np.clip((1.0 - ss(0.07, 0.24, d)) * tex, 0, 1)
                mark(ob, fn, tint)
