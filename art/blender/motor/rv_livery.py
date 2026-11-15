"""Signwriting and fleet names on road vehicles: 2d's GPT-image panels (art/2d/pass5/road/<job>/cut/*.png) on thin plates.

Each sign is its own part (kind "livery", a group: "side", "door", "band", ...), same origin as the body; the engine picks at
most one per group per vehicle. A side sign is one mesh with a quad on each side, the lettering reading the right way on both.
The panel's ground colour is in the art, so the plate is opaque; it stands 4 mm off the body.

    plate(name, png, places, size)  places: [(centre (x, y, z), facing "+X" | "-X" | "+Y" | "-Y")], size (width, height) in metres
"""
import os

import bpy
import numpy as np

from lib import shapes

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "2d", "pass5", "road")


def art(job, name):
    """The path of a cut panel, e.g. art("van_1935_a", "van_1935_baker")."""
    return os.path.normpath(os.path.join(ROOT, job, "cut", name + ".png"))


def material(slot, png):
    m = bpy.data.materials.get(slot)
    if m is not None:
        return m
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(png, check_existing=True)
    tex.interpolation = "Linear"
    nt.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.42
    bsdf.inputs["Metallic"].default_value = 0.0
    m.use_backface_culling = True
    m["rs"] = 1
    return m


def fit_size(png, max_w, max_h):
    """The largest (w, h) of the art's aspect that fits max_w x max_h."""
    im = bpy.data.images.load(png, check_existing=True)
    a = im.size[0] / max(im.size[1], 1)
    w = min(max_w, max_h * a)
    return w, w / a


def plate(name, png, places, size, slot=None, ellipse=None):
    """One mesh holding a quad at each place (centre, facing), UVs so the art reads correctly from outside. ellipse (a, b, zc):
    a side panel bent round a barrel of half width a and half height b about z = zc (a tank), 6 mm off it."""
    if ellipse is not None:
        return _wrapped(name, png, places, size, slot, ellipse)
    w, h = size
    V, F, UV = [], [], []
    for (c, facing) in places:
        cx, cy, cz = c
        k = len(V)
        if facing in ("+X", "-X"):
            sx = 1 if facing == "+X" else -1
            # seen from +X the text runs toward +Y on the right (-Y is the front: on the right side the front is on the left)
            # seen from -X it runs toward -Y
            ys = (cy - sx * w / 2, cy + sx * w / 2)
            V += [(cx, ys[0], cz - h / 2), (cx, ys[1], cz - h / 2), (cx, ys[1], cz + h / 2), (cx, ys[0], cz + h / 2)]
        else:
            # seen from behind (+Y) the text runs toward -X, seen from the front toward +X
            xs = (cx + w / 2, cx - w / 2) if facing == "+Y" else (cx - w / 2, cx + w / 2)
            V += [(xs[0], cy, cz - h / 2), (xs[1], cy, cz - h / 2), (xs[1], cy, cz + h / 2), (xs[0], cy, cz + h / 2)]
        face = (k, k + 1, k + 2, k + 3)            # u runs left to right as seen from outside, the normal points out
        F.append(face)
        uvq = {k: (0.0, 0.0), k + 1: (1.0, 0.0), k + 2: (1.0, 1.0), k + 3: (0.0, 1.0)}
        UV += [uvq[i] for i in face]
    slot = slot or ("m_sign_" + name)
    ob = shapes.from_arrays(name, V, F, loop_uv=np.asarray(UV, np.float32), mat=None, part="livery", smooth=False)
    ob.data.materials.append(material(slot, png))
    # make the faces point outward (from_pydata winding above is outward for each facing)
    ob.data.update()
    return ob


def _wrapped(name, png, places, size, slot, ellipse, nu=10, nv=6):
    """A side panel on a barrel: a grid whose x follows the ellipse at each height."""
    a, b, zc = ellipse
    w, h = size
    V, F, UV = [], [], []
    for (c, facing) in places:
        cx, cy, cz = c
        sx = 1 if facing == "+X" else -1
        k0 = len(V)
        for j in range(nv + 1):
            z = cz - h / 2 + h * j / nv
            x = sx * (a * np.sqrt(max(1.0 - ((z - zc) / b) ** 2, 0.0)) + 0.006)
            for i in range(nu + 1):
                y = cy - sx * w / 2 + sx * w * i / nu
                V.append((x, y, z))
        for j in range(nv):
            for i in range(nu):
                q = (k0 + j * (nu + 1) + i, k0 + j * (nu + 1) + i + 1, k0 + (j + 1) * (nu + 1) + i + 1, k0 + (j + 1) * (nu + 1) + i)
                F.append(q)
                UV += [(i / nu, j / nv), ((i + 1) / nu, j / nv), ((i + 1) / nu, (j + 1) / nv), (i / nu, (j + 1) / nv)]
    slot = slot or ("m_sign_" + name)
    ob = shapes.from_arrays(name, V, F, loop_uv=np.asarray(UV, np.float32), mat=None, part="livery", smooth=True)
    ob.data.materials.append(material(slot, png))
    ob.data.update()
    return ob


def _cuts(*jobs, exclude=("fenwicks", "_take1")):
    """The cut panels of the jobs; a job may be "<job>/<prefix>" to take only the files that start with the prefix."""
    import glob
    out = []
    for j in jobs:
        job, _, pre = j.partition("/")
        out += sorted(glob.glob(os.path.join(ROOT, job, "cut", (pre or "") + "*.png")))
    return [p for p in out if not any(e in os.path.basename(p) for e in exclude)]


# side signs on flat-sided bodies: id -> (art jobs, x of the side, centre y, centre z, largest width, largest height)
SIDES = {
    "lorry_1972_artic_a_trailer": (("trailer_1965",), 1.255, 0.0, 2.70, 9.2, 2.0),
    "lorry_2000_artic_a_trailer": (("trailer_1995a", "trailer_1995b"), 1.318, 0.0, 2.58, 12.6, 2.5),
    # municipal fleet names and crests on the double-deckers' cream relief band (town buses; the company's buses skip "side")
    "bus_1932_dd_a": (("busband_1932",), 1.232, 0.10, 2.45, 2.6, 0.30),
    "bus_1958_dd_a": (("busband_1958",), 1.232, 0.10, 2.45, 2.6, 0.30),
    "bus_1970_dd_a": (("busband_1970",), 1.250, 0.30, 2.33, 2.6, 0.36),
}
ERA_VANS = {1905: ("van_1935_a", "van_1935_b"), 1932: ("van_1935_a", "van_1935_b"), 1948: ("van_1935_a", "van_1935_b"), 1962: ("van_1965_a", "van_1965_b"),
            1985: ("van_1995_a", "van_1995_b"), 2000: ("van_1995_a", "van_1995_b"), 2045: ("van_2045_a", "van_2045_b")}


def attach(v):
    """Fills v.liveries from the tables above and from a cargo box body's sign panel (v.sign, its era from v.era)."""
    picks = []
    if v.id in SIDES:
        jobs, x, yc, zc, mw, mh = SIDES[v.id]
        picks = [(p, x, yc, zc, mw, mh) for p in _cuts(*jobs)]
    elif getattr(v, "sign", None):
        sg = v.sign
        gen = max(k for k in ERA_VANS if k <= max(v.era + 3, 1905))
        (x, yc, zc), (mw, mh) = sg["side_r"], sg["size"]
        picks = [(p, x + 0.004, yc, zc, mw, mh) for p in _cuts(*ERA_VANS[gen])]
    if getattr(v, "blind", None):             # the destination blind over the screen: one of 2d's fourteen places
        x, y, z, w, h = v.blind
        for png in _cuts("blinds"):
            name = os.path.splitext(os.path.basename(png))[0]
            ww, hh = fit_size(png, w, h)
            v.liveries.append({"name": name, "png": png, "places": [((x, y - 0.006, z), "-Y")], "size": (ww, hh), "group": "blind"})
    for sp in getattr(v, "sign_specs", []):   # signs a body asked for (tippers, tanks, coaches): one group each
        for png in _cuts(*sp["jobs"]):
            w, h = fit_size(png, sp["w"], sp["h"])
            name = os.path.splitext(os.path.basename(png))[0]
            x, yc, zc = sp["x"], sp["y"], sp["z"]
            v.liveries.append({"name": name, "png": png, "places": [((abs(x), yc, zc), "+X"), ((-abs(x), yc, zc), "-X")], "size": (w, h),
                               "group": sp.get("group", "side"), "optional": True, "ellipse": sp.get("ellipse")})
    for (png, x, yc, zc, mw, mh) in picks:
        w, h = fit_size(png, mw, mh)
        name = os.path.splitext(os.path.basename(png))[0]
        v.liveries.append({"name": name, "png": png, "places": [((abs(x), yc, zc), "+X"), ((-abs(x), yc, zc), "-X")], "size": (w, h), "group": "side", "optional": True})
    return v
