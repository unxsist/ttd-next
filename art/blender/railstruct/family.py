"""The review scenes: the EXPORTED assets (the .glb files, sidecars and weathering masks Unreal gets, so run build_all
first) assembled at the real spacings on photographed ground, from the game camera, each view rendered twice: as built
(the asset's own stories only) and with the shared weathering layer previewed on top.

    tools/buildpc/bl.sh railstruct art/blender/railstruct/family.py [--only=station,viaduct] [--noweather] [--cams=far,near]

  station   station_building_a with platform 1 (side) in front of it, three tracks 8 m apart, the footbridge over two of
            them, an island platform with the island canopy, the signal box, the water tower, the goods shed and the
            coal stage. Track, ballast and ground are review props (the track kit and the terrain are other).
  viaduct   four arches and both abutments over a river. Terrain, water and track here are review props.
Nothing is exported from here. The neutral look (no "Punchy") is on purpose: this is judged next to the photographs.
"""
import math
import re
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

import lib  # noqa: E402
from lib import shapes  # noqa: E402
from ttd import wb  # noqa: E402
from railstruct import rs  # noqa: E402
from weather import assets, preview  # noqa: E402

LOOK = "AgX - Base Contrast"      # natural contrast, no colour push
SRC = {}        # asset id -> its built object, anchors, mask and how it stands
INST = []       # (placed copy, asset id)


def ensure_tint(ob):
    """COLOR_0 multiplies base colour (the contract). The glTF importer does wire the vertex colour in, but on textured
    materials its mix did not tint in Cycles (every story tint on brick, ashlar, slate and setts was missing from the
    review renders until 2026-11-13 evening), so the multiply is rebuilt here by hand for every material: base colour
    = (the texture, or the flat colour) x the mesh's colour attribute."""
    ca = ob.data.color_attributes
    if not len(ca):
        return
    for slot in ob.material_slots:
        m = slot.material
        if m is None or m.node_tree is None or m.get("rs_tinted"):
            continue
        nt = m.node_tree
        m["rs_tinted"] = True
        b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if b is None:
            continue
        sock = b.inputs["Base Color"]
        tex, seen, todo = None, set(), [l.from_node for l in sock.links]
        while todo and tex is None:                       # the image that feeds base colour, wherever the importer put it
            nd = todo.pop(0)
            if nd.name in seen:
                continue
            seen.add(nd.name)
            if nd.type == "TEX_IMAGE":
                tex = nd.outputs["Color"]
            else:
                todo += [l.from_node for i in nd.inputs for l in i.links]
        flat = tuple(sock.default_value)
        if sock.links and tex is None:                    # a flat slot: the importer's own factor, if it has one
            for nd in nt.nodes:
                if nd.type in ("MIX", "MIX_RGB"):
                    for i in nd.inputs:
                        if i.type == "RGBA" and not i.links:
                            flat = tuple(i.default_value)
        for l in list(sock.links):
            nt.links.remove(l)
        mix = nt.nodes.new("ShaderNodeMix")
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        col = nt.nodes.new("ShaderNodeVertexColor")
        col.layer_name = ca[0].name
        if tex is not None:
            nt.links.new(tex, mix.inputs[6])
        else:
            mix.inputs[6].default_value = flat if max(flat[:3]) > 0.0 else (1.0, 1.0, 1.0, 1.0)
        nt.links.new(col.outputs["Color"], mix.inputs[7])
        nt.links.new(mix.outputs[2], sock)
        spec = rs.MATS.get(re.sub(r"\.\d+$", "", m.name)) or {}
        a = b.inputs["Alpha"]                              # vertex alpha is wind sway, never opacity (the contract): unhook it everywhere
        for l in list(a.links):
            nt.links.remove(l)
        a.default_value = spec["alpha"] if spec.get("alpha") is not None else 1.0


def source(asset_id, ground=0.0, chain=False):
    """One exported asset as the engine gets it: the .glb, its sidecar's anchors and its weathering mask."""
    root = os.path.join(assets.EXPORT, "building")
    side = assets.sidecar("building", asset_id, assets.EXPORT)
    ob = assets.import_glb(os.path.join(root, asset_id + ".glb"), asset_id)
    mask = None
    w = side.get("wmask")
    if w and "noweather" not in rs.ARGS:
        mask = os.path.join(root, w["file"])
        i = w.get("uv_index", w.get("texcoord", len(ob.data.uv_layers) - 1))
        if 0 <= i < len(ob.data.uv_layers):
            ob.data.uv_layers[i].name = "wmask"
    elif "noweather" not in rs.ARGS:
        print("family:", asset_id, "has no weathering mask in its sidecar")
    ensure_tint(ob)
    SRC[asset_id] = dict(ob=ob, anchors=side.get("anchors") or {}, mask=mask, ground=ground, chain=chain, age=side.get("age"), damp=side.get("damp"))
    ob.hide_render = True
    return ob


def place(asset_id, x=0.0, y=0.0, z=0.0, rot=0.0):
    d = shapes.duplicate(SRC[asset_id]["ob"], f"{asset_id}_{len(INST)}")
    d.hide_render = False
    d.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    INST.append((d, asset_id))
    return d


def weather_all(damp=0.3, soot=0.5, ground=None):
    """The shared layer, as the engine will lay it: each copy with its asset's suggested age and its own seed; the pieces
    that chain weather in world space, so their joints do not show."""
    for k, (d, aid) in enumerate(INST):
        s = SRC[aid]
        gz = (ground or {}).get(aid, s["ground"])
        preview.apply(d, age=s["age"] or rs.AGE.get(aid, 0.5), damp=s.get("damp") or damp, soot=soot, seed=k * 7 + 1, category="building", mask=s["mask"],
                      anchors=s["anchors"], ground=gz, world=s["chain"])


# ---------------------------------------------------------------- photographed ground (review props)

def _tools(mat):
    nt = mat.node_tree

    def new(kind, **props):
        n = nt.nodes.new(kind)
        for k, v in props.items():
            setattr(n, k, v)
        return n

    def link(a, b):
        nt.links.new(a, b)

    def math_(op, a, b=None, clamp=False):
        n = new("ShaderNodeMath", operation=op, use_clamp=clamp)
        for i, v in enumerate((a, b)):
            if v is None:
                continue
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                link(v, n.inputs[i])
        return n.outputs[0]

    return nt, new, link, math_


def ground_mat(name, base, layers=(), vary=0.22, rough=0.93, bump=1.0, tint=(1.0, 1.0, 1.0)):
    """Ground from the world library's photographs, laid from above in world metres. `base` is one name or two (mixed by a
    slow noise, so no tile repeats in view); `layers` are (name, mask) on top, a mask being ("rect", xc, hx, yc, hy, soft,
    wobble), ("below", z, soft, wobble) or ("noise", scale, lo, hi)."""
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    nt, new, link, math_ = _tools(m)
    bsdf = nt.nodes["Principled BSDF"]
    co = new("ShaderNodeTexCoord").outputs["Object"]
    xyz = new("ShaderNodeSeparateXYZ")
    link(co, xyz.inputs[0])

    def noise(scale, detail=3.0, seed=0.0):
        mp = new("ShaderNodeMapping")
        mp.inputs["Location"].default_value = (seed * 37.1, seed * 11.7, 0.0)
        link(co, mp.inputs["Vector"])
        n = new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = scale
        n.inputs["Detail"].default_value = detail
        link(mp.outputs[0], n.inputs["Vector"])
        return n.outputs["Fac"]

    def step(v, lo, hi):
        r = new("ShaderNodeMapRange", interpolation_type="SMOOTHSTEP")
        link(v, r.inputs["Value"])
        r.inputs["From Min"].default_value = lo
        r.inputs["From Max"].default_value = hi
        return r.outputs["Result"]

    def photo(tex, rot=0.0):
        e = rs.world_entry(tex)
        if e is None:
            print("family: no photograph for", tex)
            return None
        cu, cv = (float(v) for v in e["covers_m"])
        mp = new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1.0 / cu, 1.0 / cv, 1.0)
        mp.inputs["Rotation"].default_value = (0.0, 0.0, rot)
        link(co, mp.inputs["Vector"])
        out = []
        for k in ("albedo", "normal"):
            t = new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(os.path.join(rs.WORLD_LIB, e["files"][k]), check_existing=True)
            if k == "normal":
                t.image.colorspace_settings.name = "Non-Color"
            link(mp.outputs[0], t.inputs[0])
            out.append(t.outputs["Color"])
        return out

    def mix(a, b, f):
        if a is None or b is None:
            return a or b
        res = []
        for i in range(2):
            n = new("ShaderNodeMix", data_type="RGBA", blend_type="MIX")
            if isinstance(f, (int, float)):
                n.inputs[0].default_value = f
            else:
                link(f, n.inputs[0])
            link(a[i], n.inputs[6])
            link(b[i], n.inputs[7])
            res.append(n.outputs[2])
        return res

    names = (base,) if isinstance(base, str) else tuple(base)
    cur = photo(names[0])
    if len(names) > 1:
        cur = mix(cur, photo(names[1], rot=0.6), step(noise(0.035, 4.0, 1.0), 0.40, 0.62))
    for i, (tex, mk) in enumerate(layers):
        if mk[0] in ("rect", "patches"):          # patches: (.., scale, lo, hi) a noise inside the rectangle
            xc, hx, yc, hy, soft, wob = mk[1:7]
            dx = math_("SUBTRACT", hx, math_("ABSOLUTE", math_("SUBTRACT", xyz.outputs[0], xc)))
            dy = math_("SUBTRACT", hy, math_("ABSOLUTE", math_("SUBTRACT", xyz.outputs[1], yc)))
            d = math_("ADD", math_("MINIMUM", dx, dy), math_("MULTIPLY", math_("SUBTRACT", noise(0.35, 4.0, 2.0 + i), 0.5), wob * 2.0))
            f = step(d, -soft, soft)
            if mk[0] == "patches":
                f = math_("MULTIPLY", f, step(noise(mk[7], 4.0, 9.0 + i), mk[8], mk[9]))
        elif mk[0] == "below":
            _, z, soft, wob = mk
            d = math_("ADD", math_("SUBTRACT", z, xyz.outputs[2]), math_("MULTIPLY", math_("SUBTRACT", noise(0.3, 4.0, 3.0 + i), 0.5), wob * 2.0))
            f = step(d, -soft, soft)
        else:
            f = step(noise(mk[1], 4.0, 5.0 + i), mk[2], mk[3])
        cur = mix(cur, photo(tex, rot=0.3 * (i + 1)), f)
    hsv = new("ShaderNodeHueSaturation")
    link(cur[0], hsv.inputs["Color"])
    link(math_("ADD", 1.0 - vary * 0.5, math_("MULTIPLY", noise(0.018, 2.0, 7.0), vary)), hsv.inputs["Value"])
    col = hsv.outputs["Color"]
    if tuple(tint) != (1.0, 1.0, 1.0):
        t = new("ShaderNodeMix", data_type="RGBA", blend_type="MULTIPLY")
        t.inputs[0].default_value = 1.0
        link(col, t.inputs[6])
        t.inputs[7].default_value = (*tint, 1.0)
        col = t.outputs[2]
    link(col, bsdf.inputs["Base Color"])
    nm = new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = bump
    link(cur[1], nm.inputs["Color"])
    link(nm.outputs[0], bsdf.inputs["Normal"])
    bsdf.inputs["Roughness"].default_value = rough
    return m


def water_mat():
    m = bpy.data.materials.new("review_river")
    m.use_nodes = True
    nt, new, link, math_ = _tools(m)
    b = nt.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (0.020, 0.030, 0.022, 1.0)
    b.inputs["Roughness"].default_value = 0.045
    co = new("ShaderNodeTexCoord").outputs["Object"]
    p = os.path.join(rs.WORLD_LIB, "water_ripples", "normal.png")
    if os.path.exists(p):
        mp = new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1.0 / 14.0, 1.0 / 9.0, 1.0)
        link(co, mp.inputs["Vector"])
        t = new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(p, check_existing=True)
        t.image.colorspace_settings.name = "Non-Color"
        link(mp.outputs[0], t.inputs[0])
        nm = new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = 0.045
        link(t.outputs["Color"], nm.inputs["Color"])
        link(nm.outputs[0], b.inputs["Normal"])
    else:
        n = new("ShaderNodeTexNoise")
        n.inputs["Scale"].default_value = 1.4
        link(co, n.inputs["Vector"])
        bp = new("ShaderNodeBump")
        bp.inputs["Strength"].default_value = 0.06
        link(n.outputs["Fac"], bp.inputs["Height"])
        link(bp.outputs[0], b.inputs["Normal"])
    return m


def _flat(name, color, rough=0.6, metal=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1.0)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    return m


def _grid(name, fn, x0, x1, y0, y1, step, mat):
    xs = np.arange(x0, x1 + 1e-6, step)
    ys = np.arange(y0, y1 + 1e-6, step)
    X, Y = np.meshgrid(xs, ys)
    Z = fn(X, Y)
    v = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1)
    nx, ny = len(xs), len(ys)
    faces = [(j * nx + i, j * nx + i + 1, (j + 1) * nx + i + 1, (j + 1) * nx + i) for j in range(ny - 1) for i in range(nx - 1)]
    me = bpy.data.meshes.new(name)
    me.from_pydata(v.tolist(), [], faces)
    me.shade_smooth()
    me.materials.append(mat)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


_track_mats = {}


def track(length, x=0.0, y=0.0, z=0.0, rot=0.0, name="track"):
    """A stand-in for the track kit: a ballast bed 0.30 m high, sleepers and rails with their tops 0.45 m up."""
    g = rs.Geo(9)
    h = length / 2
    g.prism("m_matte", [(-1.9, -0.05), (1.9, -0.05), (1.35, 0.30), (-1.35, 0.30)], -h, h, axis="x", tint=(0.20, 0.185, 0.165))
    n = int(length / 0.72)
    for i in range(n):
        sx = -h + (i + 0.5) * length / n
        g.box("m_timber", (sx - 0.125, -1.28, 0.25), (sx + 0.125, 1.28, 0.325), tint=g.jit((0.5, 0.5, 0.5), 0.2))
    for s in (-1, 1):
        g.box("m_iron", (-h, s * 0.7525 - 0.035, 0.31), (h, s * 0.7525 + 0.035, 0.45), tint=(0.25, 0.23, 0.22))
    ob = g.to_object(name)
    if not _track_mats:
        _track_mats["ballast"] = ground_mat("review_ballast", ("ballast_stained", "ballast_fine"), vary=0.25, bump=1.5)
        _track_mats["sleeper"] = ground_mat("review_sleeper", "sleeper_timber", vary=0.3, tint=(0.62, 0.58, 0.54))
        _track_mats["rail"] = _flat("review_rail", (0.085, 0.060, 0.045), 0.55, 0.6)
    for slot in ob.material_slots:
        nm = slot.material.name
        slot.material = _track_mats["sleeper" if "timber" in nm else "rail" if "iron" in nm else "ballast"]
    ob.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z")
    return ob


def shoot(tag, cams, **common):
    """Every camera once as built, once weathered."""
    obs = [d for d, _ in INST]
    samples = int(rs.ARGS.get("samples", 40))
    for state in ("clean", "weathered"):
        if state == "weathered":
            if "noweather" in rs.ARGS:
                break
            weather_all(ground=common.get("ground_of"))
        for cname, kw in cams:
            if "cams" in rs.ARGS and cname not in rs.ARGS["cams"].split(","):
                continue
            if "norender" in rs.ARGS:
                continue
            k = dict(ground=False, figure=False, look=LOOK, samples=samples)
            k.update({a: b for a, b in common.items() if a != "ground_of"})
            k.update(kw)
            wb.gamecam(obs, wb.out(f"family_{tag}_{cname}_{state}.jpg"), **k)


# ---------------------------------------------------------------- the viaduct over the river

WATER_Z = -14.3


def viaduct_scene():
    from railstruct import viaduct as V
    lib.reset()
    SRC.clear()
    INST.clear()
    _track_mats.clear()
    source("viaduct_arch_8m", ground=None, chain=True)
    source("viaduct_abutment", ground=None, chain=True)
    for y in (-12.0, -4.0, 4.0, 12.0):
        place("viaduct_arch_8m", y=y)
    place("viaduct_abutment", y=16.0)
    place("viaduct_abutment", y=-16.0, rot=180.0)
    th = math.radians(38.0)

    def terrain(X, Y):
        t = np.abs(Y)
        bed = -14.0 - 1.0 * np.clip(1.0 - (t / 7.0) ** 2, 0.0, 1.0)
        k = np.clip((t - 9.0) / 16.0, 0.0, 1.0)
        valley = bed + 13.65 * k * k * (3 - 2 * k)
        fill = -0.38 - np.clip(np.abs(X) - 3.0, 0.0, None) / 1.5
        # the fill lies only behind the abutment and its wing walls
        ay = t - 16.0
        behind = (ay - 1.02) * (-math.sin(th)) + (np.abs(X) - V.HW) * math.cos(th) <= -0.95
        behind = np.where(np.abs(X) < V.HW, ay > 1.2, behind & (ay > 1.0))
        lumps = 0.10 * np.sin(X * 0.21 + Y * 0.13) + 0.07 * np.sin(X * 0.53 - Y * 0.37) + 0.05 * np.sin(X * 1.1 + Y * 0.9)
        return np.where(behind, np.maximum(valley, fill), valley) + lumps * np.clip(t / 12.0, 0, 1)

    gm = ground_mat("review_valley", ("grass_rough", "meadow_flowers"),
                    layers=[("pasture", ("noise", 0.02, 0.50, 0.66)), ("river_bank", ("below", WATER_Z + 1.25, 0.7, 0.9))], vary=0.3)
    _grid("terrain", terrain, -120, 120, -90, 90, 0.5, gm)
    _grid("river", lambda X, Y: np.full_like(X, WATER_Z), -400, 400, -15, 15, 5.0, water_mat())
    track(46.0, rot=90.0)
    kw = dict(sun_az=328.0, sun_el=37.0, ground_of={"viaduct_arch_8m": WATER_Z})
    shoot("viaduct", [("far", dict(shot=(170.0, 105.0, 2.0, 27.0), az=247.0, target=(0, 0, -6.5))),
                      ("near", dict(shot=(44.0, 70.0, 2.8, 16.0), az=236.0, target=(0, 2.0, -5.5))),
                      ("pier", dict(shot=(30.0, 70.0, 2.8, 6.0), az=250.0, target=(0, 0.0, -10.5)))], **kw)


# ---------------------------------------------------------------- the station

def station_scene():
    lib.reset()
    SRC.clear()
    INST.clear()
    _track_mats.clear()
    F = 1.40
    source("station_building_a")
    for aid in ("platform_side_8m", "platform_side_plain_8m"):
        source(aid, chain=True)
    for aid in ("platform_ramp_8m", "platform_ramp_8m_m", "platform_ramp_plain_8m", "platform_ramp_plain_8m_m", "signal_box_a", "water_tower_a",
                "goods_shed_a", "coal_stage_a"):
        source(aid)
    source("platform_canopy_8m", ground=F, chain=True)
    source("platform_canopy_end", ground=None)
    source("footbridge_a", ground=F)
    place("station_building_a")
    T1, T2, T3 = -8.0, -16.0, -24.0
    XB = -14.0                      # the footbridge
    # platform 1: on the station side of track 1 (module +X side -> world +Y: rotate +90)
    for x in (-20.0, -12.0, -4.0, 4.0, 12.0):
        fenced = abs(x) > 8.0 and abs(x - XB) > 6.0
        place("platform_side_8m" if fenced else "platform_side_plain_8m", x=x, y=T1, rot=90.0)
    place("platform_ramp_8m", x=-28.0, y=T1, rot=90.0)
    place("platform_ramp_8m_m", x=20.0, y=T1, rot=90.0)
    # the island between track 2 and track 3: two plain modules back to back
    for x in (-20.0, -12.0, -4.0, 4.0, 12.0):
        place("platform_side_plain_8m", x=x, y=T2, rot=-90.0)
        place("platform_side_plain_8m", x=x, y=T3, rot=90.0)
    place("platform_ramp_plain_8m_m", x=-28.0, y=T2, rot=-90.0)
    place("platform_ramp_plain_8m", x=-28.0, y=T3, rot=90.0)
    place("platform_ramp_plain_8m", x=20.0, y=T2, rot=-90.0)
    place("platform_ramp_plain_8m_m", x=20.0, y=T3, rot=90.0)
    # the island canopy: two modules and their ends
    for x in (0.0, 8.0):
        place("platform_canopy_8m", x=x, y=-20.0, rot=90.0)
    place("platform_canopy_end", x=-4.0, y=-20.0, rot=-90.0)
    place("platform_canopy_end", x=12.0, y=-20.0, rot=90.0)
    # the footbridge over tracks 1 and 2, its stairs coming down toward the building
    place("footbridge_a", x=XB, y=(T1 + T2) / 2, rot=90.0)
    place("signal_box_a", x=27.0, y=-2.5)
    place("water_tower_a", x=-29.5, y=-3.0)
    place("goods_shed_a", x=20.0, y=-32.0, rot=90.0)
    place("coal_stage_a", x=-24.0, y=-29.5, rot=180.0)
    for ty in (T1, T2, T3):
        track(150.0, y=ty, name=f"track_{int(-ty)}")
    gm = ground_mat("review_station_ground", ("grass_rough", "pasture"),
                    layers=[("grass_worn", ("rect", 0.0, 82.0, -18.5, 23.5, 2.0, 2.0)),
                            ("cinder_ash", ("rect", 0.0, 78.0, -19.0, 20.4, 1.0, 1.1)),
                            ("ballast_weedy", ("patches", 0.0, 78.0, -19.0, 20.4, 1.0, 1.1, 0.07, 0.50, 0.66)),
                            ("grass_worn", ("patches", 0.0, 78.0, -19.0, 20.4, 1.0, 1.1, 0.045, 0.60, 0.72)),
                            ("earth_path", ("rect", 0.0, 13.0, 7.0, 5.2, 1.2, 1.3))], vary=0.26)
    _grid("ground", lambda X, Yv: 0.02 * np.sin(X * 0.4) * np.sin(Yv * 0.33), -420, 420, -420, 420, 6.0, gm)
    kw = dict(sun_az=246.0, sun_el=36.0)
    shoot("station", [("far", dict(shot=(170.0, 76.0, 1.8, 38.0), target=(-2.0, -14.0, 2.0))),
                      ("near", dict(shot=(50.0, 70.0, 2.4, 24.0), az=206.0, target=(-0.5, -3.5, 3.4))),
                      ("platform", dict(shot=(25.0, 50.0, 2.8, 8.0), az=101.0, target=(0.5, -5.2, 3.4)))], **kw)


def main():
    if "norender" in rs.ARGS:
        return
    only = rs.ARGS.get("only", "viaduct,station").split(",")
    if "viaduct" in only:
        viaduct_scene()
    if "station" in only:
        station_scene()


if __name__ == "__main__":
    main()
