"""The weathering preview: wraps an asset's own materials with the weathering recipe, so review renders show it aged.

    from weather import assets, preview
    ob, side = assets.load("house_cottage_a")                          # the copy that carries the wmask UV layer
    preview.apply(ob, age=0.5, category=side["category"], mask=side["wmask"]["path"], anchors=side["anchors"])

or, in an area's own build script, on the object it just built:

    info = masks.bake(ob, "house_cottage_a", wb.out())                 # adds the UV layer, writes the mask
    preview.apply(ob, age=0.5, category="building", mask=info["path"], anchors=anchors)

It is the recipe of docs/art/weathering.md with the numbers of recipe.json, the same the Unreal master material uses:
the asset's own base colour, roughness and metallic go in, the weathered ones come out. Nothing is baked and the
asset's textures are not touched; every wrapped material is a copy, so other objects that share it stay as they were.
`preview.remove(ob)` puts the originals back.
"""
import json
import math
import os
import re

import bpy

from . import assets
from .nodes import B

HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, "recipe.json"), encoding="utf-8") as _f:
    RECIPE = json.load(_f)

SOOT_RADIUS = {"smoke": 2.4, "chimney": 1.8, "soot": 2.0}


def classify(slot_name, category=None):
    """The weathering class of a material slot (None: not weathered), by the first matching rule of recipe.json."""
    name = re.sub(r"\.\d+$", "", slot_name)
    for rx, cat, cls in RECIPE["slots"]:
        if (cat is None or cat == category) and re.search(rx, name):
            return cls
    return None


def params(cls, **over):
    k = dict(RECIPE["defaults"])
    k.update(RECIPE["classes"].get(cls, {}))
    k.update(over)
    return k


def _image(path, srgb=False):
    im = bpy.data.images.load(path, check_existing=True)
    im.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    return im


def _overlay(name, kind="mask"):
    return _image(os.path.join(assets.OVERLAYS, name, kind + ".png"), srgb=(kind == "color"))


def soot_sources(anchors):
    """[(x, y, z, radius)] from a sidecar's anchors: the smoke and chimney points."""
    out = []
    for name, p in sorted((anchors or {}).items()):
        for key, rad in SOOT_RADIUS.items():
            if name.startswith(key):
                out.append((float(p[0]), float(p[1]), float(p[2]), rad))
    return out[:4]


def _wrap(mat, k, age, damp, soot, seed, mask_im, sources, north, offset=(0.0, 0.0, 0.0)):
    nt = mat.node_tree
    bsdf = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if bsdf is None:
        return False
    b = B(nt)

    def src(name):
        s = bsdf.inputs[name]
        if s.is_linked:
            return s.links[0].from_socket
        v = s.default_value
        return tuple(v) if hasattr(v, "__len__") else float(v)

    C, r, m = src("Base Color"), src("Roughness"), src("Metallic")

    def e(a0, a1):                      # an effect's own onset over age
        t = min(max((age - a0) / (a1 - a0), 0.0), 1.0)
        return t * t * (3 - 2 * t)

    # ---------------------------------------------------------------- where am I
    tc = b.node("ShaderNodeTexCoord")
    geo = b.node("ShaderNodeNewGeometry")
    P = tc.outputs["Object"]
    px, py, pz = b.sep(P)
    nx, ny, _ = b.sep(tc.outputs["Normal"])
    _, _, nz = b.sep(geo.outputs["Normal"])
    up = b.sat(nz)
    side = b.sub(1.0, b.abs(nz))
    sideish = b.sub(1.0, b.ss(0.6, 0.98, nz))
    h = b.sub(pz, k["ground"])
    nth = b.sat(b.vm("DOT_PRODUCT", geo.outputs["Normal"], tuple(north)))
    so_x, so_y, so_z = (seed * 1.37) % 7.0, (seed * 2.11) % 5.0, (seed * 0.73) % 3.0

    def box(name, covers, kind="mask", shift=(0.0, 0.0, 0.0)):
        v = b.vm("ADD", b.scalec(P, 1.0 / covers), (shift[0] + so_x + offset[0] / covers, shift[1] + so_y + offset[1] / covers,
                                                     shift[2] + so_z + offset[2] / covers))
        col, alpha = b.image(_overlay(name, kind), v, projection="BOX", blend=0.2)
        return col

    # ---------------------------------------------------------------- the mask
    if mask_im is not None:
        uv = b.node("ShaderNodeUVMap", uv_map="wmask")
        mc, sky = b.image(mask_im, uv.outputs["UV"], extension="EXTEND")
        Mr, Mg, Mb = b.sepc(mc)
    else:
        Mr, Mg, Mb, sky = 0.12, 0.0, 0.0, 1.0
    shelter = b.sub(1.0, sky)

    # ---------------------------------------------------------------- overlays
    Gr = box("grunge_blotch", 4.0)
    Gr2 = box("grunge_blotch", 11.0, shift=(0.37, 0.11, 0.53))
    Du = box("dust_speckle", 1.0)
    macro = b.add(b.mul(Gr, 0.55), b.mul(Gr2, 0.65))
    u = b.mix(b.add(px, offset[0]), b.add(py, offset[1]), b.gt(b.abs(nx), b.abs(ny)))          # the horizontal direction along the face
    d = b.mul(b.sub(1.0, Mb), 2.5)                           # metres below the run-off source
    vs = b.min(b.max(b.sub(1.0, b.div(d, 2.0)), 0.003), 0.997)

    def strip(name, v, shift):
        col, _ = b.image(_overlay(name), b.xyz(b.add(b.div(u, 2.0), shift + so_x), v, 0.0))
        return col

    # ---------------------------------------------------------------- 1 tone and fading
    h1 = math.modf(abs(math.sin(seed * 12.9898) * 43758.5453))[0]      # no two instances the same tone, or quite the same hue
    h2 = math.modf(abs(math.sin(seed * 78.233) * 12543.21))[0]
    tone = 1.0 + k["inst"] * (2.0 * h1 - 1.0)
    warm = 0.5 * k["inst"] * (2.0 * h2 - 1.0)
    C = b.mulc(C, (tone * (1.0 + warm), tone, tone * (1.0 - warm)))
    C = b.scalec(C, b.add(1.0, b.mul(b.sub(b.add(b.mul(Gr2, 0.6), b.mul(Gr, 0.4)), 0.38), 2.4 * k["var"])))
    f = b.sat(b.mul(k["fade"] * e(0.1, 0.9), b.add(0.35, b.mul(0.65, sky)), b.add(0.25, b.mul(1.5, macro))))
    lum = b.luma(C)
    C = b.mixc(C, b.mulc(b.rgb(lum, lum, lum), tuple(k["fade_tint"])), f)

    # ---------------------------------------------------------------- 2 wash in the recesses, dust film where rain does not wash
    g = b.sat(b.mul(Mr, b.add(0.5, macro), 1.6 * k["wash"] * e(0.0, 0.5)))
    C = b.mixc(C, tuple(k["wash_col"]), b.mul(g, 0.85))
    d0 = b.sat(b.mul(k["film"] * e(0.05, 0.7), b.add(0.25, macro),
                     b.add(0.15, b.mul(1.1, b.mul(shelter, side)), b.mul(0.45, up)), b.add(0.5, b.mul(1.2, Du))))
    C = b.mixc(C, tuple(k["dust_col"]), b.mul(d0, 0.7))

    # ---------------------------------------------------------------- 3 streaks, stains, cracks
    st = 0.0
    if k["streak"] > 0 or k["leak"] > 0:
        St = strip("streaks_rain", vs, 0.0)
        Lk = strip("streaks_leak", vs, 0.31)
        s0 = b.mul(b.ss(0.02, 0.3, Mb), sideish, e(0.05, 0.6), b.add(0.25, b.mul(0.75, sky)))
        beard = b.mul(b.pow(Mb, 2.0), b.add(0.15, b.mul(1.1, macro)), 0.55 * k["streak"])     # the soft stain under every source
        runs = b.mul(St, 2.4 * k["streak"], b.add(0.15, b.mul(1.3, b.ss(0.2, 0.7, Gr))))       # in groups, with calm stretches between
        st = b.sat(b.mul(s0, b.add(runs, b.mul(Lk, 1.8 * k["leak"], b.ss(0.3, 0.55, Gr2)), beard)))
        C = b.mixc(C, tuple(k["streak_col"]), st)
    if k["stain"] > 0:
        ws = b.sat(b.mul(box("water_stain", 2.0), 1.5 * k["stain"] * e(0.15, 0.8), b.add(0.3, macro)))
        C = b.mixc(C, b.mulc(C, (0.62, 0.56, 0.48)), ws)
    if k["efflo"] > 0:
        ef = b.sat(b.mul(box("water_stain", 2.0, shift=(0.5, 0.25, 0.4)), 1.5 * k["efflo"] * e(0.2, 0.8), sky, side))
        C = b.mixc(C, (0.72, 0.70, 0.66), b.mul(ef, 0.55))
    if k["cracks"] > 0:
        cr = b.sat(b.mul(box("cracks", 2.0), 2.0 * k["cracks"] * e(0.3, 1.0)))
        C = b.mixc(C, b.scalec(C, 0.35), cr)

    # ---------------------------------------------------------------- 4 wear: the layer below shows; rust
    w = 0.0
    ru = 0.0
    t = k["wear"] * e(0.15, 1.0)
    if t > 0:
        Ch = box("paint_chips", 1.0)
        wsrc = b.add(b.mul(Mg, 0.62), b.mul(Ch, 0.5, b.add(0.35, b.mul(0.65, macro))), b.mul(b.sub(Du, 0.2), 0.1))
        w = b.ss(1.0 - t, 1.0 - t + 0.12, wsrc)
        C = b.mixc(C, tuple(k["under_col"]), w)
    if k["rust"] > 0 or k["bloom"] > 0:
        Rm = box("rust", 1.0)
        ru = b.sat(b.add(b.mul(w, k["rust"] * e(0.3, 0.9), b.add(0.5, Rm)),
                         b.mul(Rm, 1.5 * k["bloom"] * e(0.35, 1.0), b.add(0.3, b.mul(0.7, Mr), b.mul(0.4, macro)))))
        C = b.mixc(C, b.scalec(box("rust", 1.0, "color"), 0.8), ru)

    # ---------------------------------------------------------------- 5 what grows: algae at the damp foot, moss and lichen
    a0 = b.pow(b.sat(b.sub(1.0, b.div(h, k["damp_h"]))), 1.5)
    al = 0.0
    if k["algae"] > 0:
        al = b.sat(b.mul(b.add(b.mul(box("algae_damp", 2.0), 1.7), 0.25), a0, 2.0 * k["algae"] * e(0.1, 0.8) * (0.5 + damp),
                         b.add(0.45, b.mul(0.55, nth))))
        C = b.mixc(C, b.mulc(C, (0.50, 0.56, 0.38)), b.mul(al, 0.8))
        C = b.mixc(C, (0.09, 0.11, 0.06), b.mul(al, 0.25))
    mo = 0.0
    if k["moss"] > 0:
        field = b.mul(b.add(b.mul(up, up, 0.8), b.mul(0.9, Mr, up), b.mul(0.5, a0)), b.add(0.6, b.mul(0.7, nth)),
                      b.add(0.3, b.mul(0.7, sky)), 8.0 * k["moss"] * e(0.1, 0.75) * (0.6 + 0.8 * damp), b.add(0.05, b.mul(1.7, macro)))
        clump = b.add(0.12, b.mul(1.25, b.ss(0.22, 0.6, Gr2)))                 # in colonies, with bare stretches between
        mo = b.mul(box("moss_lichen", 1.0), b.ss(0.30, 0.75, b.mul(field, clump)))
        C = b.mixc(C, b.scalec(box("moss_lichen", 1.0, "color"), 0.75), mo)

    # ---------------------------------------------------------------- 6 what settles: soot, low dust, splash, droppings, oil
    sf = 0.0
    for sx, sy, sz, rad in sources:
        dist = b.vm("DISTANCE", P, (sx, sy, sz))
        near = b.pow(b.sat(b.sub(1.0, b.div(dist, rad))), 1.3)
        below = b.mul(Mb, b.sat(b.sub(1.0, b.div(dist, rad * 2.2))), 0.9)       # washed down the run-off below the source
        one = b.max(near, below)
        sf = one if isinstance(sf, float) else b.max(sf, one)
    So = box("soot", 2.0)
    amount = b.add(b.mul(sf, soot * k["soot_src"] * 1.6), b.mul(up, k["soot_self"] * e(0.0, 0.6)))
    so = b.sat(b.mul(amount, b.add(b.mul(So, 0.75), 0.6), b.add(0.7, b.mul(0.6, up), b.mul(0.4, Mr))))
    C = b.mixc(C, (0.020, 0.019, 0.018), b.mul(so, 0.9))
    dl = 0.0
    if k["dust"] > 0:
        dl = b.sat(b.mul(b.pow(b.sat(b.sub(1.0, b.div(h, k["dust_h"]))), 1.6), b.add(0.35, b.mul(1.1, Du)), b.add(0.5, macro),
                         1.3 * k["dust"] * e(0.0, 0.5)))
        C = b.mixc(C, tuple(k["dust_col"]) if k["dust_col"][0] > 0.15 else tuple(RECIPE["defaults"]["dust_col"]), b.mul(dl, 0.8))
    sp = 0.0
    if k["splash"] > 0:
        Mu = strip("mud_splash", b.min(b.max(b.div(h, 2.0), 0.003), 0.997), 0.17)
        sp = b.sat(b.mul(Mu, 1.6 * k["splash"] * e(0.0, 0.4), side, b.add(0.2, b.mul(1.5, macro))))
        C = b.mixc(C, tuple(k["earth_col"]), b.mul(sp, 0.7))
    if k["bird"] > 0:
        bd = b.sat(b.mul(box("bird_droppings", 1.0), b.pow(up, 3.0), b.add(0.3, b.mul(2.0, Mg)), 3.0 * k["bird"] * e(0.3, 1.0)))
        C = b.mixc(C, (0.82, 0.82, 0.78), bd)
    oi = 0.0
    stripe = 0.0
    if k["stripe"] > 0 or k["railrust"] > 0 or k["verge"] > 0:       # track: across the track is the object's x
        ax = b.abs(px)
        if k["stripe"] > 0:
            stripe = b.mul(b.sub(1.0, b.ss(0.18, 0.62, ax)), up, k["stripe"])
        if k["railrust"] > 0:
            rr = b.sat(b.mul(b.sub(1.0, b.ss(0.06, 0.30, b.abs(b.sub(ax, 0.75)))), up, k["railrust"], b.add(0.5, macro)))
            C = b.mixc(C, (0.16, 0.085, 0.045), b.mul(rr, 0.55))
        if k["verge"] > 0:
            vg = b.sat(b.mul(b.ss(1.25, 2.1, ax), k["verge"] * e(0.2, 0.9), b.add(0.2, b.mul(1.3, macro))))
            C = b.mixc(C, b.mulc(C, (0.55, 0.62, 0.36)), b.mul(vg, 0.8))
    if k["oil"] > 0 or k["stripe"] > 0:
        Oi = box("oil_grease", 1.0)
        oi = b.sat(b.add(b.mul(b.add(b.mul(Oi, 1.6), b.mul(0.2, Mr)), k["oil"], b.add(0.5, macro)),
                         b.mul(stripe, b.add(0.30, b.mul(0.9, Oi), b.mul(0.5, Gr)))))
        C = b.mixc(C, (0.014, 0.012, 0.010), b.mul(oi, 0.85))

    # ---------------------------------------------------------------- 7 wet
    wt = b.mul(damp * k["porous"], b.sat(b.add(b.mul(0.7, a0), b.mul(0.4, Mr), b.mul(0.6, st), b.mul(0.3, al))))
    C = b.scalec(C, b.mix(1.0, 0.68, wt))

    # ---------------------------------------------------------------- 8 roughness and metal
    dep = b.sat(b.add(d0, dl, b.mul(st, 0.8), so, mo, sp, b.mul(al, 0.5), ru))
    r = b.mix(r, 0.92, dep)
    r = b.mix(r, k["under_rough"], b.mul(w, b.sub(1.0, ru)))
    r = b.mix(r, 0.3, oi)
    r = b.mix(r, b.mul(r, 0.5), wt)
    r = b.sat(b.add(r, b.mul(b.sub(macro, 0.45), k["rvar"])))
    m = b.mix(m, k["under_metal"], w)
    m = b.mix(m, 0.0, b.sat(b.add(dep, ru)))

    for name, val in (("Base Color", C), ("Roughness", r), ("Metallic", m)):
        s = bsdf.inputs[name]
        for ln in list(s.links):
            nt.links.remove(ln)
        b.put(s, val)
    return True


def apply(ob, age=0.5, damp=0.3, soot=0.5, seed=0, category="building", mask=None, anchors=None, ground=None, north=(0.0, 1.0, 0.0),
          classes=None, world=None, verbose=False):
    """Weathers every material slot of `ob` that has a weathering class.

      age, damp, soot   the instance's numbers, 0..1 (docs/art/weathering.md, "Parameters")
      seed              any number: shifts every overlay, so two copies of an asset never match
      category          the asset's category ("rolling", "building", ...): some slot names mean different things on a vehicle
      mask              path of the asset's <id>_wmask.png (the object must carry the UV layer "wmask"); None: no mask, the
                        engine-computable part of the recipe only
      anchors           the sidecar's anchors: smoke and chimney points become soot sources
      ground            height (object space) of the ground the asset stands on, for splash, damp and dust; default 0
                        (rolling stock: 0 is the rail top, which is what the dust skirt is measured from), or the asset's
                        lowest point when that is more than a metre below its origin (viaduct and bridge pieces)
      classes           {slot name: class} to override the slot table
      world             True: the overlays are laid out in world space (seed ignored), so pieces that chain into one thing (track
                        panels, platform and wall lengths, viaduct arches, fences) weather as one, with no seam at the joints.
                        False: in the object's own space, shifted by the seed (anything that moves or stands alone).
                        Default: True for the category "track", False otherwise
    Returns {slot name: class} of what was wrapped."""
    mask_im = _image(mask) if mask else None
    sources = soot_sources(anchors)
    if world is None:
        world = category == "track"
    offset = (0.0, 0.0, 0.0)
    if world:           # the object's position seen in its own frame: same orientation, same pattern, continuous across pieces
        offset = tuple(ob.matrix_world.to_3x3().inverted() @ ob.matrix_world.translation)
        seed = 0
    done = {}
    for slot in ob.material_slots:
        mat = slot.material
        if mat is None or mat.node_tree is None:
            continue
        base = re.sub(r"\.\d+$", "", mat.name)
        cls = (classes or {}).get(base) or classify(base, category)
        if not cls:
            continue
        k = params(cls)
        if ground is not None:
            k["ground"] = ground
        else:
            # an asset whose origin is not on the ground (a viaduct arch hangs 17 m below its deck): measure from its lowest point
            zmin = min(v[2] for v in ob.bound_box)
            if zmin < -1.0:
                k["ground"] = zmin + 0.12
        new = mat.copy()
        new["wx_original"] = mat.name
        if _wrap(new, k, float(age), float(damp), float(soot), float(seed), mask_im, sources, north, offset):
            slot.material = new
            done[base] = cls
        else:
            bpy.data.materials.remove(new)
    if verbose:
        print("weathered", ob.name, done)
    return done


def remove(ob):
    """Puts back the materials `apply` replaced."""
    for slot in ob.material_slots:
        mat = slot.material
        if mat is not None and "wx_original" in mat:
            orig = bpy.data.materials.get(mat["wx_original"])
            if orig is not None:
                slot.material = orig
                if mat.users == 0:
                    bpy.data.materials.remove(mat)
