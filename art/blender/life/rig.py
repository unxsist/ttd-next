"""Rigs, skinning and the vertex-animation baker of the life area (docs/art/asset-contract.md, "Animated life").

A figure is animated by a small skeleton held in numpy, not by a Blender armature: bones are rest segments, a pose gives
every bone a rotation and a new head position, and the mesh follows by linear-blend skinning. The weights do not come from
bone heat or distance: every vertex already knows which sculpted part it belongs to (common.Field.owner_at), and every
part knows its bone or its blend of bones (the `skin` tag set while sculpting), so a sleeve can never pick up the trunk
and a suitcase is rigid on its hand. A few smoothing passes over the mesh edges then soften the joints.

    weights, names = rig.weights(field, ob)                 # (verts, bones)
    frames = rig.skin(rest_verts, weights, [pose, ...])     # (frames, verts, 3): pose = {bone: (R 3x3, t 3)}
    block = rig.write_vat(ob, clips, out_dir, asset_id)     # textures, the vat UV layer, the sidecar block

Axes: Blender asset axes, front -Y, up +Z, metres. +X is the figure's left.
"""
import math
import os

import bpy
import numpy as np

from common import img, shapes

FPS = 30


# ---------------------------------------------------------------- rotations

def rot(axis, deg):
    """Rotation matrix about an axis (any length) by degrees."""
    a = np.asarray(axis, float)
    n = np.linalg.norm(a)
    if n < 1e-12 or abs(deg) < 1e-12:
        return np.eye(3)
    x, y, z = a / n
    t = math.radians(deg)
    c, s = math.cos(t), math.sin(t)
    C = 1 - c
    return np.array([[c + x * x * C, x * y * C - z * s, x * z * C + y * s],
                     [y * x * C + z * s, c + y * y * C, y * z * C - x * s],
                     [z * x * C - y * s, z * y * C + x * s, c + z * z * C]])


def rx(d):
    return rot((1, 0, 0), d)


def ry(d):
    return rot((0, 1, 0), d)


def rz(d):
    return rot((0, 0, 1), d)


def align(a, b):
    """The smallest rotation that turns direction a into direction b."""
    a = np.asarray(a, float)
    b = np.asarray(b, float)
    a = a / max(np.linalg.norm(a), 1e-12)
    b = b / max(np.linalg.norm(b), 1e-12)
    v = np.cross(a, b)
    s = np.linalg.norm(v)
    c = float(a @ b)
    if s < 1e-9:
        if c > 0:
            return np.eye(3)
        p = np.cross(a, (1.0, 0.0, 0.0))
        if np.linalg.norm(p) < 1e-6:
            p = np.cross(a, (0.0, 1.0, 0.0))
        return rot(p, 180.0)
    return rot(v, math.degrees(math.atan2(s, c)))


def ik2(a, c, l1, l2, pole):
    """Two-bone IK: the middle joint between a and c (bent toward pole) and the reachable end."""
    a, c, pole = np.asarray(a, float), np.asarray(c, float), np.asarray(pole, float)
    v = c - a
    d = float(np.linalg.norm(v))
    along = v / max(d, 1e-9)
    d = min(max(d, abs(l1 - l2) + 1e-4), l1 + l2 - 1e-5)
    x = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
    h = math.sqrt(max(l1 * l1 - x * x, 0.0))
    perp = pole - (pole @ along) * along
    n = np.linalg.norm(perp)
    perp = perp / n if n > 1e-6 else np.array([0.0, -1.0, 0.0])
    return a + along * x + perp * h, a + along * d


# ---------------------------------------------------------------- time curves (all periodic over a loop, u in 0..1)

def smooth(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def bump(u, start, rise, hold, fall):
    """0 .. 1 .. 0 over a loop: rises from `start` during `rise`, holds, falls. All in loop fractions; wraps."""
    d = (u - start) % 1.0
    if d < rise:
        return float(smooth(d / rise))
    if d < rise + hold:
        return 1.0
    if d < rise + hold + fall:
        return float(1.0 - smooth((d - rise - hold) / fall))
    return 0.0


def wave(u, cycles=1, phase=0.0):
    return math.sin(2 * math.pi * (cycles * u + phase))


def sway(u, seed, amps=(1.0, 0.5, 0.3), cycles=(1, 2, 3)):
    """A loop-periodic wander in about -1..1: a few sines with seeded phases."""
    r = np.random.RandomState(seed)
    return float(sum(a * math.sin(2 * math.pi * (c * u + r.uniform())) for a, c in zip(amps, cycles)) / sum(amps))


# ---------------------------------------------------------------- weights

def weights(field, ob, bones, smooth_passes=4, pin=None):
    """Skin weights of a mesh object from the field it was sculpted from.
      field   common.Field: owner_at() names the part of every vertex; its `skin` is a bone name or fn(P) -> {bone: weight array}
      bones   list of bone names (the column order)
      pin     fn(V, owner_bone_names) -> bool array: vertices that keep their unsmoothed weights (soles, rigid props)
    Returns (verts, bones) float32, rows summing to 1."""
    V = shapes.verts_of(ob)
    P = field.to_field(V)
    owner = field.owner_at(P)
    idx = {b: i for i, b in enumerate(bones)}
    W = np.zeros((len(V), len(bones)), np.float32)
    for pi in np.unique(owner):
        m = owner == pi
        sk = field.parts[pi].get("skin")
        if sk is None:
            raise ValueError(f"part {pi} has no skin tag")
        if callable(sk):
            for b, w in sk(P[m]).items():
                W[m, idx[b]] += np.asarray(w, np.float32)
        else:
            W[m, idx[sk]] = 1.0
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
    W0 = W.copy()
    me = ob.data
    ed = np.empty(len(me.edges) * 2, np.int32)
    me.edges.foreach_get("vertices", ed)
    ed = ed.reshape(-1, 2)
    deg = np.maximum(np.bincount(ed.ravel(), minlength=len(V)), 1).astype(np.float32)[:, None]
    for _ in range(smooth_passes):
        acc = np.zeros_like(W)
        np.add.at(acc, ed[:, 0], W[ed[:, 1]])
        np.add.at(acc, ed[:, 1], W[ed[:, 0]])
        W = 0.5 * W + 0.5 * acc / deg
    if pin is not None:
        keep = pin(V, owner)
        W[keep] = W0[keep]
    W /= np.maximum(W.sum(1, keepdims=True), 1e-9)
    return W, owner


def skin(V, W, poses, bones):
    """Linear-blend skinning. V (verts, 3) rest positions, poses = list of {bone: (R, t)} with p' = R @ p + t.
    Returns (frames, verts, 3) float32."""
    Vd = np.asarray(V, np.float64)
    out = np.empty((len(poses), len(V), 3), np.float32)
    for f, pose in enumerate(poses):
        acc = np.zeros((len(V), 3))
        for i, b in enumerate(bones):
            w = W[:, i]
            m = w > 1e-5
            if not m.any():
                continue
            R, t = pose[b]
            acc[m] += w[m, None] * (Vd[m] @ np.asarray(R).T + np.asarray(t))
        out[f] = acc
    return out


def vertex_normals(P, tris):
    """Area-weighted vertex normals for every frame. P (frames, verts, 3), tris (n, 3). Returns unit normals, same shape."""
    out = np.zeros_like(P)
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    for f in range(len(P)):
        v = P[f]
        fn = np.cross(v[b] - v[a], v[c] - v[a])
        n = np.zeros_like(v)
        np.add.at(n, a, fn)
        np.add.at(n, b, fn)
        np.add.at(n, c, fn)
        out[f] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    return out


def tris_of(ob):
    me = ob.data
    me.calc_loop_triangles()
    t = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", t)
    return t.reshape(-1, 3)


# ---------------------------------------------------------------- the foot-slide check of the contract

def foot_slide(P, verts, stride, tol=0.008):
    """How far planted points move over the ground per frame, in cm, once the stride is added back.
      P       (frames, verts, 3) of one looping clip, on the spot
      verts   indices of the sole vertices of one foot (or hoof)
      stride  metres the instance travels per loop (toward -Y); 0 for clips that stay put
    A sole vertex bears weight in a step f -> f + 1 when it is within `tol` of the lowest point that foot ever reaches in the frames
    f - 1 .. f + 2: on the ground before, during and after, which leaves out the frame it lands in and the frame it leaves. Returns (max, mean)."""
    n = len(P)
    Q = P[:, verts, :].astype(np.float64).copy()
    Q[:, :, 1] -= (stride * np.arange(n) / n)[:, None]
    nxt = np.roll(Q, -1, axis=0).copy()
    nxt[-1, :, 1] -= stride                      # the loop's last frame runs into the first, one stride on
    d = np.linalg.norm((nxt - Q)[:, :, :2], axis=2) * 100.0
    floor = Q[:, :, 2].min()
    near = Q[:, :, 2] < floor + tol
    on = near & np.roll(near, -1, axis=0) & np.roll(near, 1, axis=0) & np.roll(near, -2, axis=0)
    if not on.any():
        return 0.0, 0.0
    return float(d[on].max()), float(d[on].mean())


# ---------------------------------------------------------------- textures

def _save_exr_rgb16(path, a):
    """a: (rows, width, 3) float, top row first. Written as 16-bit float RGB, raw (no colour management), then read back and compared."""
    h, w = a.shape[:2]
    im = bpy.data.images.new("_vat", w, h, alpha=False, float_buffer=True, is_data=True)
    px = np.ones((h, w, 4), np.float32)
    px[..., :3] = a[::-1]
    im.pixels.foreach_set(px.ravel())
    sc = bpy.context.scene
    st = sc.render.image_settings
    old = (st.file_format, st.color_mode, st.color_depth, st.exr_codec)
    try:
        st.media_type = "IMAGE"
    except Exception:  # noqa: BLE001
        pass
    st.file_format = "OPEN_EXR"
    st.color_mode = "RGB"
    st.color_depth = "16"
    st.exr_codec = "ZIP"
    os.makedirs(os.path.dirname(path), exist_ok=True)
    im.save_render(path, scene=sc)
    try:
        st.file_format, st.color_mode, st.color_depth, st.exr_codec = old
    except Exception:  # noqa: BLE001
        pass
    bpy.data.images.remove(im)
    back = bpy.data.images.load(path, check_existing=False)
    back.colorspace_settings.name = "Non-Color"
    bw, bh = back.size
    b = np.empty(bw * bh * back.channels, np.float32)
    back.pixels.foreach_get(b)
    b = b.reshape(bh, bw, back.channels)[::-1, :, :3]
    bpy.data.images.remove(back)
    err = float(np.abs(b - a).max())
    return err


def write_vat(ob, clips, out_dir, asset_id, fps=FPS):
    """Bakes clips to the contract's textures and adds the `vat` UV layer.
      ob      the mesh object; its vertices are set to the rest pose (frame 0 of the first clip)
      clips   [{"name", "frames": (n, verts, 3) absolute positions, "loop": bool, "stride_m": float or None, plus anything for the sidecar}]
    Returns the sidecar's "vat" block (with a "check" entry: the EXR read-back error in metres)."""
    me = ob.data
    nv = len(me.vertices)
    if nv > 4096:
        raise ValueError(f"{asset_id}: {nv} vertices, over the 4096 a vertex texture row holds")
    tris = tris_of(ob)
    rest = np.asarray(clips[0]["frames"][0], np.float32)
    rows_p, rows_n, listing = [], [], []
    lo, hi = rest.min(0).copy(), rest.max(0).copy()
    row = 0
    for c in clips:
        P = np.asarray(c["frames"], np.float32)
        n = len(P)
        N = vertex_normals(P.astype(np.float64), tris).astype(np.float32)
        extra = 0 if c.get("loop", True) else n - 1
        rows_p += [P - rest, (P[extra] - rest)[None]]
        rows_n += [N, N[extra][None]]
        lo, hi = np.minimum(lo, P.min((0, 1))), np.maximum(hi, P.max((0, 1)))
        e = {"name": c["name"], "row": row, "frames": n, "loop": bool(c.get("loop", True))}
        for k, v in c.items():
            if k not in ("name", "frames", "loop") and v is not None:
                e[k] = v
        listing.append(e)
        row += n + 1
    pos = np.concatenate(rows_p, 0)
    nrm = np.concatenate(rows_n, 0)
    p_path = os.path.join(out_dir, asset_id + "_vat_pos.exr")
    n_path = os.path.join(out_dir, asset_id + "_vat_nrm.png")
    err = _save_exr_rgb16(p_path, pos)
    img.save(n_path, np.clip(nrm * 0.5 + 0.5, 0.0, 1.0))
    # the mesh at rest, and the vat layer: every loop of vertex i at u = (i + 0.5) / width
    shapes.set_verts(ob, rest)
    li = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", li)
    if "vat" in me.uv_layers:
        me.uv_layers.remove(me.uv_layers["vat"])
    first = me.uv_layers.active
    layer = me.uv_layers.new(name="vat", do_init=False)
    uvd = np.stack([(li + 0.5) / nv, np.full(len(li), 0.5)], 1).astype(np.float32)
    layer.data.foreach_set("uv", uvd.ravel()) if not hasattr(layer, "uv") else layer.uv.foreach_set("vector", uvd.ravel())
    if first is not None:
        me.uv_layers.active = first
        first.active_render = True
    me.update()
    return {"pos": os.path.basename(p_path), "nrm": os.path.basename(n_path), "verts": int(nv), "rows": int(len(pos)), "fps": fps,
            "bounds": {"min": [round(float(x), 4) for x in lo], "max": [round(float(x), 4) for x in hi]},
            "clips": listing, "exr_readback_error_m": round(err, 6)}


# ---------------------------------------------------------------- looking at a clip: posed copies side by side

def strip_objects(ob, P, picks, spacing, origin=(0, 0, 0), along=(1, 0, 0), yaw=0.0):
    """Copies of the mesh posed at the picked frames of a clip, set out along a line and turned by yaw degrees: a strip to read a movement from.
    Returns the new objects."""
    out = []
    n = len(P)
    ax = np.asarray(along, float)
    Rz = rz(yaw)
    for k, f in enumerate(picks):
        d = ob.copy()
        d.data = ob.data.copy()
        bpy.context.scene.collection.objects.link(d)
        v = P[f % n].astype(np.float64) @ Rz.T + np.asarray(origin, float) + ax * spacing * k
        shapes.set_verts(d, v)
        d.data.update()
        d.hide_render = False
        d.hide_viewport = False
        out.append(d)
    return out
