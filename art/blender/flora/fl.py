"""Flora toolkit: real trees, as two meshes each.

  <id>_wood      a trunk that divides into limbs, branches, sub-branches, branchlets and twigs (five levels under the
                 trunk), grown level by level with each species' own branching angles, lengths, tropism and crookedness
                 inside a crown envelope, radii from the pipe model (da Vinci's rule), meshed as tapering tubes with a
                 photographic bark texture. Winter shows this alone.
  <id>_foliage   real leaves: every leaf is a few opaque triangles cut to the outline of one photographed leaf (or
                 needle spray, or blossom cluster) from a scanned specimen sheet, placed on the twigs where leaves
                 grow, facing the light, thinned in the dark inside of the crown.

Vertex colour on both: RGB = sky light reaching that point through the crown (an occupancy grid of the tree's own
leaves, marched from nine sky directions) x a small tint per bough, A = wind sway (0 at the trunk, 1 at leaf tips).
Everything is numpy, vectorised per branching level, and deterministic per seed. Metres, Z up, origin at the trunk base.

Nothing here draws a texture: leaf and bark colour come from the GPT image photographs in art/2d/flora.
"""
import json
import math
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ART_BLENDER = os.path.dirname(HERE)
ROOT = os.path.dirname(os.path.dirname(ART_BLENDER))
for _p in (ART_BLENDER, os.path.join(ROOT, "art", "tools")):
    if _p not in sys.path:
        sys.path.insert(0, _p)

from lib import bake, compat, export, img, shapes  # noqa: E402
from ttd import wb  # noqa: E402

WORK = os.path.join(ROOT, "art", "work", "flora", "tex")
SRC = os.path.join(ROOT, "art", "2d", "flora")
TODAY = "2026-11-13"
UP = np.array([0.0, 0.0, 1.0])
GOLDEN = math.radians(137.5)


def nrm(v):
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


# ================================================================ photographs -> textures

STANDIN = None
KEYS = {"magenta": (1.0, 0.0, 1.0), "blue": (0.0, 0.0, 1.0), "green": (0.0, 1.0, 0.0)}
_ATLAS = {}


def atlas(name, key="magenta", stations=(0.5,), size=1024, blade=0.16, min_area=1800, grow=1.03, band=0.09, gain=(1.0, 1.0, 1.0),
          sat=1.0, pick=None, tag="", alpha=False, hull=False, connect=0, clean=False):
    """A scanned specimen sheet -> a keyed, colour-bled texture and one outline polygon per piece.

    Every piece on the sheet stands upright (tip up). Its polygon runs base, right side stations, tip, left side stations
    (2 + 2k vertices for k stations): the opaque leaf geometry is cut to it. The stalk below the blade is left out (the
    polygon starts where the piece first reaches `blade` of its greatest width). Returns
    {"path", "els": [{"uv" (2+2k, 2), "f" (k,), "wl" (k,), "wr" (k,), "aspect"}], "mean"}; widths are in leaf lengths."""
    ck = (name, key, tuple(stations), size, blade, grow, tuple(gain), sat, tag, alpha, hull, connect, None if pick is None else tuple(pick), clean)
    if ck in _ATLAS:
        return _ATLAS[ck]
    import asset_textures as at
    src = os.path.join(SRC, name, name + ".png")
    if not os.path.exists(src) and STANDIN:                   # code tests before a photograph exists (dev.py --standin=leaf_willow)
        src, key = os.path.join(SRC, STANDIN, STANDIN + ".png"), "magenta"
        pick = None
    if not os.path.exists(src):
        raise FileNotFoundError(src)
    rgb = img.load(src)[..., :3]
    if rgb.shape[0] != size or rgb.shape[1] != size:
        rgb = img.resize(rgb, size, size, "box")
    rgba = at.chroma_key(rgb, key=KEYS[key], tol=(0.10, 0.30))
    mask = rgba[..., 3] > 0.6
    # connect > 0 joins what a thin stalk holds together (a seed head on its stem) before the pieces are told apart
    comps, lab = img.components(img.dilate(mask, connect) if connect else mask, min_area)
    comps.sort(key=lambda c: (round(c["rect"][1] / (size / 5.0)), c["rect"][0]))
    els = []
    for ci, c in enumerate(comps):
        if pick is not None and ci not in pick:
            continue
        x0, y0, x1, y1 = c["rect"]
        m = (lab[y0:y1, x0:x1] == c["label"]) & mask[y0:y1, x0:x1]
        h, w = m.shape
        has = m.any(1)
        lo = np.where(has, np.argmax(m, 1), w).astype(np.float64)
        hi = np.where(has, w - 1 - np.argmax(m[:, ::-1], 1), -1).astype(np.float64)
        ext = np.where(has, hi - lo + 1, 0)
        rows = np.nonzero(ext > blade * ext.max())[0]
        yb, yt = int(rows.max()), int(np.nonzero(has)[0].min())
        hp = float(yb - yt)
        if hp < 8:
            continue
        xb = 0.5 * (lo[yb] + hi[yb])
        top = slice(yt, min(yt + 3, h))
        xt = 0.5 * (lo[top].min() + hi[top].max())
        f, wl, wr, right, left = [], [], [], [], []
        for si, fr in enumerate(stations):
            y = yb - fr * hp
            if hull:                                          # a card that holds the whole piece between its neighbours (alpha does the outline)
                f0 = stations[si - 1] if si > 0 else 0.0
                f1 = stations[si + 1] if si + 1 < len(stations) else 1.0
                r0, r1 = int(max(yt, yb - f1 * hp)), int(min(yb, yb - f0 * hp)) + 1
                sel = has[r0:r1]
                l_, r_ = float(lo[r0:r1][sel].min()) - 2.0, float(hi[r0:r1][sel].max()) + 2.0
            else:
                r0, r1 = int(max(yt, y - band * hp)), int(min(yb, y + band * hp)) + 1
                sel = has[r0:r1]
                l_ = float(np.percentile(lo[r0:r1][sel], 20))
                r_ = float(np.percentile(hi[r0:r1][sel], 80))
            xm = xb + (xt - xb) * fr
            a, b = max(xm - l_, 2.0) * grow, max(r_ - xm, 2.0) * grow
            f.append(fr); wl.append(a / hp); wr.append(b / hp)
            right.append((x0 + xm + b, y0 + y)); left.append((x0 + xm - a, y0 + y))
        pts = [(x0 + xb, y0 + yb)] + right + [(x0 + xt, y0 + yt)] + left[::-1]
        uv = np.array([(px / size, 1.0 - py / size) for px, py in pts], np.float32)
        els.append({"uv": uv, "f": np.array(f), "wl": np.array(wl), "wr": np.array(wr), "aspect": float(ext.max() / hp), "px": hp,
                    "rect": (x0, y0, x1, y1), "index": ci})
    col = rgba[..., :3]
    if clean and key == "magenta":
        # Thin stems and ferny leaves are mostly edge pixels, and an edge pixel is part background: up to a third magenta
        # passes the key and would turn every stem purple-brown. So: take the key's share out of the pixels near the edge
        # (magenta adds equally to red and blue), then give the outermost pixel and all the background the colour of the
        # plant just inside.
        c = rgb.copy()
        near = mask & ~img.erode(mask, 3)
        d = np.clip(np.minimum(c[..., 0], c[..., 2]) - c[..., 1], 0.0, None) * near
        c[..., 0] -= d
        c[..., 2] -= d
        inner = img.erode(mask, 1)
        col = np.where(inner[..., None], c, img.bleed(c, inner.astype(np.float32)))
    mean = col[mask].mean(0)
    if tuple(gain) != (1.0, 1.0, 1.0) or sat != 1.0:
        lin = img.to_lin(col)
        yv = img.luma(lin)[..., None]
        col = img.to_srgb(np.clip((yv + (lin - yv) * sat) * np.asarray(gain, np.float32), 0.0, 1.0))
    os.makedirs(WORK, exist_ok=True)
    path = os.path.join(WORK, f"{name}{tag}_atlas{'_a' if alpha else ''}.png")
    img.save(path, np.concatenate([col, rgba[..., 3:4]], -1) if alpha else col)
    out = {"path": path, "els": els, "mean": mean.tolist(), "name": name, "alpha": alpha, "raw": (mask, lab, comps), "size": size}
    print(f"atlas {name}{tag}: {len(els)} pieces, mean colour {np.round(mean, 3).tolist()}, "
          f"pieces (index: x0 y0 x1 y1) {['%d: %d %d %d %d' % (e['index'], *e['rect']) for e in els]}")
    _ATLAS[ck] = out
    return out


def cut_pieces(at, pick=None, band_px=18, max_bands=30, gap=4, min_run=2, grow=1.0):
    """The pieces of a specimen sheet as flat triangle meshes that follow their real outline, for plants too open for one
    polygon (a flowering stem, a seed head, a reed with its leaves). Each piece is cut into horizontal bands; every run of
    plant inside a band becomes a quad from its extent at the band's lower edge to its extent at the upper edge, tapering
    to a point where the run starts or ends inside the band. Opaque geometry: no alpha mask.
    Returns [{"xy" (V, 2) in piece heights (x from the foot of the stem, y 0 at the foot to 1 at the tip), "uv" (V, 2),
    "tris" (T, 3), "index", "aspect"}], in sheet order."""
    mask, lab, comps = at["raw"]
    size = at["size"]
    out = []
    for ci, c in enumerate(comps):
        if pick is not None and ci not in pick:
            continue
        x0, y0, x1, y1 = c["rect"]
        m = (lab[y0:y1, x0:x1] == c["label"]) & mask[y0:y1, x0:x1]
        rows = np.nonzero(m.any(1))[0]
        if not len(rows):
            continue
        yt, yb = int(rows.min()), int(rows.max())
        hp = float(yb - yt + 1)
        foot = np.nonzero(m[max(yb - 3, yt):yb + 1].any(0))[0]
        xb = 0.5 * (foot.min() + foot.max())
        nb = int(np.clip(round(hp / band_px), 4, max_bands))
        edges = np.linspace(yt, yb + 1, nb + 1).round().astype(int)
        V, UV, T = [], [], []
        for b in range(nb):
            r0, r1 = int(edges[b]), int(edges[b + 1])
            if r1 <= r0:
                continue
            sub = m[r0:r1]
            d = np.diff(sub.any(0).astype(np.int8), prepend=0, append=0)
            runs = []
            for s, e in zip(np.flatnonzero(d == 1).tolist(), np.flatnonzero(d == -1).tolist()):
                if runs and s - runs[-1][1] < gap:
                    runs[-1][1] = e
                else:
                    runs.append([s, e])
            for s, e in runs:
                if e - s < min_run:
                    continue
                # the run's extent on the band's two edge rows (a row either side), so the quads of neighbouring bands
                # meet and the outline is one broken line through the shape, not a staircase
                top = np.flatnonzero(m[max(r0 - 1, 0):r0 + 2, s:e].any(0))
                bot = np.flatnonzero(m[max(r1 - 2, 0):r1 + 1, s:e].any(0))
                tl, tr = (s + top.min(), s + top.max() + 1) if len(top) else (None, None)
                bl, br = (s + bot.min(), s + bot.max() + 1) if len(bot) else (None, None)
                if tl is None and bl is None:
                    tl, tr, bl, br = s, e, s, e
                elif tl is None:                              # the run ends inside the band: a tip
                    tl = tr = 0.5 * (bl + br)
                elif bl is None:
                    bl = br = 0.5 * (tl + tr)
                i0 = len(V)
                for px, py in ((bl - grow, r1), (br + grow, r1), (tr + grow, r0), (tl - grow, r0)):
                    V.append(((px - xb) / hp, (yb + 1 - py) / hp))
                    UV.append(((x0 + px) / size, 1.0 - (y0 + py) / size))
                T += [(i0, i0 + 1, i0 + 2), (i0, i0 + 2, i0 + 3)]
        out.append({"xy": np.array(V, np.float64), "uv": np.array(UV, np.float32), "tris": np.array(T, np.int64), "index": ci, "aspect": (x1 - x0) / hp})
    print(f"cut {at['name']}: " + ", ".join(f"{p['index']}: {len(p['tris'])} tris" for p in out))
    return out


def stem_mesh(sites, pieces, F, rng):
    """Stems at the sites, each one a cut piece (cut_pieces) stood on its foot along the site's direction, turned to a random
    side, bent a little and twisted along its length so it is never edge-on to the camera over its whole height.
    Returns (verts, tris, loop_uv, colors, normals, loop_uv1)."""
    N = len(sites["pos"])

    def per_piece(key):
        v = list(F.get(key) or [])[:len(pieces)]
        return np.asarray(v + [1.0] * (len(pieces) - len(v)), np.float64)
    w_el, el_size = per_piece("weights"), per_piece("el_size")
    lo, hi = F.get("size_var", (0.8, 1.15))
    rd, nu = F.get("root_dark", 0.6), F.get("normal_up", 0.5)
    tone = np.asarray(F.get("tone", (1.0, 1.0, 1.0)), np.float64)
    parts = []
    for i in range(N):
        e = int(rng.choice(len(pieces), p=w_el / w_el.sum()))
        pc = pieces[e]
        if not len(pc["tris"]):
            continue
        ln = F["size"] * el_size[e] * rng.uniform(lo, hi)
        a = sites["tan"][i]
        h = rng.normal(size=3)
        h[2] = 0.0
        n = nrm(h - a * (h @ a))
        w = np.cross(a, n)
        x = pc["xy"][:, 0] * ln                               # no mirroring: it would turn the faces against their normals, and a
        #                                                       two-sided card seen from behind is its mirror image anyway
        y = pc["xy"][:, 1]
        tw = rng.normal(0.0, F.get("twist", 0.5)) * y
        side = w[None, :] * np.cos(tw)[:, None] + n[None, :] * np.sin(tw)[:, None]
        bend = F.get("bend", 0.12) * rng.uniform(0.3, 1.0)
        P = sites["pos"][i] + a[None, :] * (y * ln)[:, None] + side * x[:, None] + n[None, :] * (bend * ln * y ** 2)[:, None]
        nr = nrm(n[None, :] * np.cos(tw)[:, None] - w[None, :] * np.sin(tw)[:, None])
        nr = nrm(nr * (1.0 - nu) + UP[None, :] * nu)
        yc = np.clip(y, 0.0, 1.0)
        C = np.empty((len(y), 4))
        C[:, :3] = (rng.uniform(0.88, 1.0) * (rd + (1.0 - rd) * yc ** 0.7))[:, None] * tone[None, :]
        C[:, 3] = yc
        UV = pc["uv"][pc["tris"].ravel()]
        parts.append((P, pc["tris"], UV, C, nr, np.repeat(np.array([[rng.random(), 0.0]]), len(UV), 0)))
    return merge(parts)


def bark(name, tile_m=0.8, normal=1.5, rough=(0.88, -0.06, 0.04), gain=(1.0, 1.0, 1.0), sat=1.0, size=1024, tag="", bands="coarse"):
    """A photographic bark swatch -> tiling albedo, normal (OpenGL) and ORM. Cached in art/work/flora/tex."""
    import asset_textures as at
    os.makedirs(WORK, exist_ok=True)
    src = os.path.join(SRC, name, name + ".png")
    base = os.path.join(WORK, name + tag)
    key = json.dumps([name, os.path.getsize(src), tile_m, normal, list(rough), list(gain), sat, size, bands])
    out = {"albedo": base + ".png", "normal": base + "_n.png", "orm": base + "_orm.png", "tile_m": tile_m, "name": name + tag}
    if os.path.exists(base + ".key") and open(base + ".key").read() == key and all(os.path.exists(out[k]) for k in ("albedo", "normal", "orm")):
        return out
    rgb = img.load(src)[..., :3]
    a, n, r, _h, info = at.process_swatch(rgb, tile_m, size, normal, tuple(rough), 0.125, bands, True)
    lin = img.to_lin(a)
    y = img.luma(lin)[..., None]
    a = img.to_srgb(np.clip((y + (lin - y) * sat) * np.asarray(gain, np.float32), 0.0, 1.0))
    img.save(out["albedo"], a)
    img.save(out["normal"], n)
    bake.pack_orm(1.0, r, 0.0, out["orm"])
    with open(base + ".key", "w") as fh:
        fh.write(key)
    print(f"bark {name}{tag}: seam {info['seam_after']['score']}, albedo mean {info['albedo']['mean']}")
    return out


# ================================================================ materials

def _img(nt, path, data=False):
    n = nt.nodes.new("ShaderNodeTexImage")
    n.image = bpy.data.images.load(path, check_existing=True)
    n.image.colorspace_settings.name = "Non-Color" if data else "sRGB"
    return n


def _times_vertex_colour(nt, src):
    vc = nt.nodes.new("ShaderNodeVertexColor")
    vc.layer_name = "Color"
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs[0].default_value = 1.0
    nt.links.new(src, mix.inputs[6])
    nt.links.new(vc.outputs["Color"], mix.inputs[7])
    return mix.outputs[2]


def bark_material(slot, tex, normal_strength=1.0):
    """Opaque bark: base colour = photograph x vertex colour, normal map, ORM. What the glTF exporter reads."""
    m = bpy.data.materials.get(slot)
    if m:
        return m
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    m.use_backface_culling = True                              # closed tubes: one-sided in the glTF
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    nt.links.new(_times_vertex_colour(nt, _img(nt, tex["albedo"]).outputs["Color"]), bsdf.inputs["Base Color"])
    nm = nt.nodes.new("ShaderNodeNormalMap")
    nm.inputs["Strength"].default_value = normal_strength
    nt.links.new(_img(nt, tex["normal"], True).outputs["Color"], nm.inputs["Color"])
    nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    sp = nt.nodes.new("ShaderNodeSeparateColor")
    nt.links.new(_img(nt, tex["orm"], True).outputs["Color"], sp.inputs["Color"])
    nt.links.new(sp.outputs["Green"], bsdf.inputs["Roughness"])
    g = nt.nodes.new("ShaderNodeGroup")
    g.node_tree = export._gltf_output_group()
    nt.links.new(sp.outputs["Red"], g.inputs["Occlusion"])
    return m


def leaf_material(slot, at, rough=0.48, through=0.38, through_tint=(1.25, 1.2, 0.45)):
    """Leaves: base colour = photograph x vertex colour, two-sided. For the review renders a share of the light passes
    through the blade (a translucent lobe, yellower than the surface, as a backlit leaf is); export_mode(True) unhooks
    that so the glTF exporter sees a plain Principled material. Unreal gets the same from its two-sided foliage model."""
    m = bpy.data.materials.get(slot)
    if m:
        return m
    m = bpy.data.materials.new(slot)
    m.use_nodes = True
    m.use_backface_culling = False
    nt = m.node_tree
    bsdf = nt.nodes.get("Principled BSDF")
    out = [n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"][0]
    col = _times_vertex_colour(nt, _img(nt, at["path"]).outputs["Color"])
    nt.links.new(col, bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = rough
    tint = nt.nodes.new("ShaderNodeMix")
    tint.data_type = "RGBA"
    tint.blend_type = "MULTIPLY"
    tint.inputs[0].default_value = 1.0
    nt.links.new(col, tint.inputs[6])
    tint.inputs[7].default_value = (*through_tint, 1.0)
    tr = nt.nodes.new("ShaderNodeBsdfTranslucent")
    nt.links.new(tint.outputs[2], tr.inputs["Color"])
    mix = nt.nodes.new("ShaderNodeMixShader")
    mix.name = "fl_through"
    mix.inputs[0].default_value = through
    nt.links.new(bsdf.outputs[0], mix.inputs[1])
    nt.links.new(tr.outputs[0], mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs["Surface"])
    if at.get("alpha"):                                       # flowering stems and reed sprays: the photograph's outline as a mask
        tex = [n for n in nt.nodes if n.type == "TEX_IMAGE"][0]
        rnd = nt.nodes.new("ShaderNodeMath")                  # alpha -> Round -> Alpha is what the glTF exporter writes as alphaMode MASK
        rnd.operation = "ROUND"
        nt.links.new(tex.outputs["Alpha"], rnd.inputs[0])
        nt.links.new(rnd.outputs[0], bsdf.inputs["Alpha"])
        clear = nt.nodes.new("ShaderNodeBsdfTransparent")
        cut = nt.nodes.new("ShaderNodeMixShader")
        cut.name = "fl_cut"
        nt.links.new(rnd.outputs[0], cut.inputs[0])
        nt.links.new(clear.outputs[0], cut.inputs[1])
        nt.links.new(mix.outputs[0], cut.inputs[2])
        nt.links.new(cut.outputs[0], out.inputs["Surface"])
    return m


def export_mode(on):
    """True: every leaf material is a plain Principled (for the glTF exporter). False: with the translucent lobe (renders)."""
    for m in bpy.data.materials:
        if not m.use_nodes or "fl_through" not in m.node_tree.nodes:
            continue
        nt = m.node_tree
        out = [n for n in nt.nodes if n.type == "OUTPUT_MATERIAL"][0]
        src = nt.nodes["Principled BSDF"] if on else nt.nodes.get("fl_cut") or nt.nodes["fl_through"]
        nt.links.new(src.outputs[0], out.inputs["Surface"])


# ================================================================ mesh plumbing

def tri_mesh(name, verts, tris, loop_uv, colors, normals, loop_uv1=None, mat=None):
    """A mesh object from numpy: verts (N, 3), tris (F, 3), loop_uv (F*3, 2), colors (N, 4), normals (N, 3), and for
    foliage loop_uv1 (F*3, 2): a second UV layer "Leaf" that holds a random number per leaf and one per bough."""
    verts = np.ascontiguousarray(verts, np.float32)
    tris = np.ascontiguousarray(tris, np.int32)
    me = bpy.data.meshes.new(name)
    nf = len(tris)
    me.vertices.add(len(verts))
    me.vertices.foreach_set("co", verts.ravel())
    me.loops.add(nf * 3)
    me.loops.foreach_set("vertex_index", tris.ravel())
    me.polygons.add(nf)
    me.polygons.foreach_set("loop_start", np.arange(0, nf * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("use_smooth", np.ones(nf, bool))
    me.update(calc_edges=True)
    compat.set_uv_data_mesh(me, np.ascontiguousarray(loop_uv, np.float32), "UVMap")
    if loop_uv1 is not None:
        compat.set_uv_data_mesh(me, np.ascontiguousarray(loop_uv1, np.float32), "Leaf")
        me.uv_layers.active = me.uv_layers["UVMap"]
        me.uv_layers["UVMap"].active_render = True
    ca = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
    ca.data.foreach_set("color", np.ascontiguousarray(np.clip(colors, 0.0, 1.0), np.float32).ravel())
    me.color_attributes.active_color = ca
    me.color_attributes.render_color_index = 0
    if normals is not None:
        me.normals_split_custom_set_from_vertices(np.ascontiguousarray(normals, np.float32).tolist())
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    if mat is not None:
        me.materials.append(mat)
    return ob


def tri_mesh_multi(name, parts):
    """One mesh object from [(arrays, material)]: one slot per material, in order."""
    mats, counts = [], []
    for arr, mat in parts:
        if mat not in mats:
            mats.append(mat)
        counts.append((len(arr[1]), mats.index(mat)))
    ob = tri_mesh(name, *merge([p[0] for p in parts]))
    for m in mats:
        ob.data.materials.append(m)
    ob.data.polygons.foreach_set("material_index", np.concatenate([np.full(n, i, np.int32) for n, i in counts]))
    return ob


def merge(parts):
    """Concatenates (verts, tris, loop_uv, colors, normals) tuples."""
    V, T, UV, C, N, U1 = [], [], [], [], [], []
    off = 0
    for p in parts:
        v, t, uv, c, n = p[:5]
        V.append(v); T.append(t + off); UV.append(uv); C.append(c); N.append(n)
        if len(p) > 5:
            U1.append(p[5])
        off += len(v)
    out = (np.concatenate(V), np.concatenate(T), np.concatenate(UV), np.concatenate(C), np.concatenate(N))
    return out + (np.concatenate(U1),) if len(U1) == len(parts) else out


# ================================================================ the crown envelope

class Envelope:
    """The space a crown may fill: a radius profile over height, pushed in and out by a few broad bumps so no crown is a
    solid of revolution, with optional bites (a limb lost in a storm)."""

    def __init__(self, z0, z1, radius, profile, rng, bump=0.18, bumps=7, squash=(1.0, 1.0), bites=0, offset=(0.0, 0.0)):
        self.z0, self.z1, self.R = z0, z1, radius
        pr = np.asarray(profile, np.float64)
        self.pz, self.pr = pr[:, 0], pr[:, 1]
        self.squash = squash
        self.off = np.asarray(offset, np.float64)
        b = rng.normal(size=(bumps, 3))
        b[:, 2] *= 0.6
        self.bdir = nrm(b)
        self.bamp = rng.uniform(-bump, bump, bumps)
        self.bites = []
        for _ in range(bites):
            d = nrm(np.array([rng.normal(), rng.normal(), rng.uniform(0.0, 0.8)]))
            self.bites.append((d, rng.uniform(0.35, 0.55)))
        self.centre = np.array([self.off[0], self.off[1], z0 + 0.5 * (z1 - z0)])

    def s(self, P):
        """Normalised radius: below 1 is inside."""
        zn = (P[:, 2] - self.z0) / (self.z1 - self.z0)
        prof = np.interp(zn, self.pz, self.pr, left=0.0, right=0.0)
        d = nrm(P - self.centre)
        mod = 1.0 + (self.bamp[None, :] * np.clip(d @ self.bdir.T, 0.0, 1.0) ** 3).sum(1)
        for bd, depth in self.bites:
            mod = mod * (1.0 - depth * np.clip((d @ bd - 0.7) / 0.3, 0.0, 1.0))
        r = np.hypot((P[:, 0] - self.off[0]) / self.squash[0], (P[:, 1] - self.off[1]) / self.squash[1])
        return r / np.maximum(self.R * prof * mod, 1e-3)

    def cap(self, pos, d, length, steps=12):
        """How far a shoot from pos along d may run before it leaves the envelope (at most length)."""
        ts = np.linspace(1.0 / steps, 1.0, steps)
        out = np.ones((len(pos), steps), bool)
        for k, t in enumerate(ts):
            out[:, k] = self.s(pos + d * (length * t)[:, None]) > 1.0
        first = np.where(out.any(1), out.argmax(1), steps)
        return length * first / steps


# ================================================================ growing the wood

class Level:
    """All branches of one order: P (nb, m, 3) points, R (nb, m) radii, G (nb, m) path length from the ground."""
    pass


def _grow(start, d0, length, segs, rng, up=0.0, wig=0.0, sag=0.0, flat=0.0, hang=0.0):
    """Shoots of `segs` segments from start along d0. up turns them toward the sky over their length (negative: down),
    sag bends them down more the further out they are, wig is the crookedness per segment (radians, roughly), flat pulls
    them toward the horizontal, hang makes them fall toward the vertical (weeping)."""
    nb = len(start)
    P = np.zeros((nb, segs + 1, 3))
    P[:, 0] = start
    d = d0.copy()
    seg = (length / segs)[:, None]
    for k in range(1, segs + 1):
        P[:, k] = P[:, k - 1] + d * seg
        f = k / segs
        nd = d + UP * ((up - sag * f * 2.0) / segs)
        if wig:
            nd = nd + rng.normal(0.0, wig, (nb, 3))
        if flat:
            nd[:, 2] *= 1.0 - flat / segs
        if hang:
            nd = nd * (1.0 - hang) + np.array([0.0, 0.0, -1.0]) * hang
        d = nrm(nd)
    return P


def _on_parent(par, pid, t):
    """Position, tangent and path length at parameter t on the parents' polylines."""
    m = par.P.shape[1] - 1
    x = np.clip(t, 0.0, 1.0) * m
    j = np.minimum(x.astype(np.int64), m - 1)
    fr = (x - j)[:, None]
    a, b = par.P[pid, j], par.P[pid, j + 1]
    g = par.G[pid, j] + (par.G[pid, j + 1] - par.G[pid, j]) * fr[:, 0]
    return a + (b - a) * fr, nrm(b - a), g, j


def _frame(tan):
    ref = np.where(np.abs(tan[:, 2:3]) > 0.92, np.array([[1.0, 0.0, 0.0]]), UP[None, :])
    u = nrm(ref - tan * (ref * tan).sum(1, keepdims=True))
    return u, np.cross(tan, u)


def _spawn(par, S, rng, env, li):
    L = par.length
    nb = len(L)
    if "count" in S:
        n = rng.integers(S["count"][0], S["count"][1] + 1, nb)
    else:
        x = L * S.get("per_m", 1.0) * (S["span"][1] - S["span"][0]) * rng.uniform(0.85, 1.15, nb)
        n = np.floor(x + rng.random(nb)).astype(np.int64)
    n = np.clip(n, S.get("nmin", 0), S.get("nmax", 100000))
    whorl = S.get("whorl")
    if whorl:
        nw = np.maximum((L * (S["span"][1] - S["span"][0]) / S["whorl_gap"]).astype(np.int64), 1)
        n = nw * whorl
    tot = int(n.sum())
    pid = np.repeat(np.arange(nb), n)
    first = np.cumsum(n) - n
    i = np.arange(tot) - first[pid]
    t0, t1 = S["span"]
    if whorl:
        wi = i // whorl
        nwp = np.maximum(n[pid] // whorl, 1)
        tt = (wi + 0.5 + rng.uniform(-0.12, 0.12, tot) * 0.0) / nwp
        tt = tt ** S.get("whorl_pow", 1.0)
        phi = wi * 0.9 + (i % whorl) * (2 * math.pi / whorl) + rng.normal(0, 0.18, tot) + rng.uniform(0, 6.28, nb)[pid]
        tt = np.clip(tt + rng.normal(0, 0.004, tot), 0, 1)
    else:
        tt = (i + rng.uniform(0.1, 0.9, tot)) / np.maximum(n[pid], 1)
        mode = S.get("phyllo", "spiral")
        if mode == "planar":                                 # left and right of the parent, in flat sprays
            phi = np.where(i % 2 == 0, 1.0, -1.0) * (math.pi / 2) + rng.normal(0, S.get("phi_jit", 0.3), tot)
        else:
            phi = rng.uniform(0, 6.28, nb)[pid] + i * GOLDEN + rng.normal(0, 0.35, tot)
    t = t0 + tt * (t1 - t0)
    pos, tan, g, _j = _on_parent(par, pid, t)
    u, v = _frame(tan)
    a0, a1 = S["angle"]
    ang = np.radians(a0 + (a1 - a0) * tt + rng.normal(0, S.get("jit", 10.0), tot))
    d = np.cos(ang)[:, None] * tan + np.sin(ang)[:, None] * (np.cos(phi)[:, None] * u + np.sin(phi)[:, None] * v)
    if S.get("lift"):
        d = nrm(d + UP * S["lift"])
    if S.get("out") and env is not None:                     # reach away from the crown's axis, toward the light
        o = pos - env.centre
        o[:, 2] = 0.0
        d = nrm(d + nrm(o) * S["out"])
    taper = S.get("taper", 0.5)
    if "len" in S:
        length = rng.uniform(S["len"][0], S["len"][1], tot)
        if "len_z" in S:                                     # length by height on the parent (excurrent crowns)
            length = length * np.interp(tt, [p[0] for p in S["len_z"]], [p[1] for p in S["len_z"]])
    else:
        length = L[pid] * rng.uniform(S["rel"][0], S["rel"][1], tot)
    length = length * (1.0 - taper * tt)
    if env is not None and S.get("clip", True):
        length = np.minimum(length, env.cap(pos, d, length * 1.0) * rng.uniform(0.86, 1.06, tot))
    dead = par.dead[pid] | (rng.random(tot) < S.get("dead", 0.0))
    keep = length > S.get("min_len", 0.04)
    if S.get("drop"):                                         # self-pruning: fewer shoots on the shaded base of the parent
        keep &= rng.random(tot) > S["drop"] * (1.0 - tt)
    pid, pos, d, length, g, t, dead = pid[keep], pos[keep], d[keep], length[keep], g[keep], t[keep], dead[keep]
    lv = Level()
    lv.P = _grow(pos, d, length, S["segs"], rng, up=S.get("up", 0.0), wig=S.get("wig", 0.0), sag=S.get("sag", 0.0), flat=S.get("flat", 0.0),
                 hang=S.get("hang", 0.0))
    if S.get("floor") is not None:                            # nothing grows into the ground
        lv.P[:, :, 2] = np.maximum(lv.P[:, :, 2], S["floor"] + 0.0 * lv.P[:, :, 2])
    seglen = np.linalg.norm(np.diff(lv.P, axis=1), axis=2)
    lv.G = g[:, None] + np.concatenate([np.zeros((len(pid), 1)), np.cumsum(seglen, 1)], 1)
    lv.par, lv.t, lv.length, lv.dead, lv.li = pid, t, length, dead, li
    return lv


def _radii(levels, r_tip, e, taper=0.02):
    """Pipe model, tips to trunk: the cross-section area (to the power e / 2) of a branch at any point is the sum of
    everything it carries beyond that point."""
    carry = None
    for lv in reversed(levels):
        nb, m = lv.P.shape[:2]
        A = np.full((nb, m), r_tip ** e)
        A = A * (1.0 + taper * e * (m - 1 - np.arange(m))[None, :])
        if carry is not None:
            pid, seg, base = carry
            S = np.zeros((nb, m))
            np.add.at(S, (pid, seg), base)
            A = A + np.cumsum(S[:, ::-1], 1)[:, ::-1]
        lv.A = A
        if lv.li > 0:
            seg = np.minimum((lv.t * (levels[lv.li - 1].P.shape[1] - 1)).astype(np.int64), levels[lv.li - 1].P.shape[1] - 2)
            carry = (lv.par, seg, A[:, 0])
    for lv in levels:
        lv.R = lv.A ** (1.0 / e)


def grow(S, seed):
    """Grows the skeleton of one tree from a species table. Returns (levels, envelope, facts)."""
    rng = np.random.default_rng(seed * 7919 + 101)
    H = rng.uniform(*S["height"])
    T = S["trunk"]
    C = S["crown"]
    R = H * rng.uniform(*C["width"]) / 2.0
    z0 = C["z0"] * H if C["z0"] < 1.0 else C["z0"]
    lean_dir = rng.uniform(0, 6.28)
    lean = T.get("lean", 0.03) * rng.uniform(0.3, 1.0)
    if "lean_dir" in T:                                       # a laid hedge: every stem leans the same way along the row
        lean_dir, lean = T["lean_dir"] + rng.normal(0, 0.45), T["lean"] * rng.uniform(0.25, 1.15)
        if rng.random() < 0.15:                               # a stem that grew up straight since the hedge was last laid
            lean *= 0.2
    env = Envelope(z0, H, R, C["profile"], rng, bump=C.get("bump", 0.18), bites=C.get("bites", 0), squash=C.get("squash", (1.0, 1.0)),
                   offset=(math.cos(lean_dir) * lean * H * 0.5, math.sin(lean_dir) * lean * H * 0.5))
    if T["len"][1] < 1000:                                    # a length in metres, or (up to 1.0) a fraction of the height
        tl = rng.uniform(*T["len"])
        tl = tl * H if tl <= 1.0 else tl
    else:                                                     # to the top (also for plants under a metre: a grass stem)
        tl = H
    tr = Level()
    d0 = nrm(np.array([[math.cos(lean_dir) * lean, math.sin(lean_dir) * lean, 1.0]]))
    tr.P = _grow(np.array([[0.0, 0.0, -0.3]]) - d0 * 0.0, d0, np.array([tl + 0.3]), T["segs"], rng, up=T.get("up", 0.3), wig=T.get("wig", 0.03))
    seglen = np.linalg.norm(np.diff(tr.P, axis=1), axis=2)
    tr.G = np.concatenate([np.zeros((1, 1)), np.cumsum(seglen, 1)], 1) - 0.3
    tr.par, tr.t, tr.length, tr.dead, tr.li = np.zeros(1, np.int64), np.zeros(1), np.array([tl + 0.3]), np.zeros(1, bool), 0
    levels = [tr]
    for li, LS in enumerate(S["levels"], 1):
        lv = _spawn(levels[-1], LS, rng, env, li)
        if "extra" in LS:                                     # a second kind of shoot on the same parents: snags, a dead limb, epicormic sprouts
            ex = _spawn(levels[-1], {**{k: v for k, v in LS.items() if k not in ("whorl", "per_m", "count", "extra", "len_z")}, **LS["extra"]}, rng, env, li)
            for k in ("P", "G", "par", "t", "length", "dead"):
                setattr(lv, k, np.concatenate([getattr(lv, k), getattr(ex, k)]))
        levels.append(lv)
    # radii: solve the pipe exponent so the trunk gets its girth
    r_tip, target = S.get("r_tip", 0.003), T["r"] * rng.uniform(0.9, 1.1)
    lo, hi = 1.25, 3.4
    for _ in range(20):
        mid = 0.5 * (lo + hi)
        _radii(levels, r_tip, mid)
        if levels[0].R[0, 1] > target:
            lo = mid
        else:
            hi = mid
    e = 0.5 * (lo + hi)
    _radii(levels, r_tip, e)
    gmax = max(float(lv.G.max()) for lv in levels)
    g0 = float(levels[0].G[0, -1]) * S.get("sway_from", 0.7)
    for lv in levels:
        lv.sway = np.clip((lv.G - g0) / max(gmax - g0, 1e-3), 0.0, 1.0) ** 1.2
    facts = {"H": H, "R": R, "exponent": e, "counts": [len(lv.length) for lv in levels], "seed": seed}
    return levels, env, facts


def ancestors(levels, li, at):
    """For every branch of level li, the index of its ancestor at level `at`."""
    idx = np.arange(len(levels[li].length))
    for k in range(li, at, -1):
        idx = levels[k].par[idx]
    return idx


# ================================================================ sky light through the crown

class Light:
    """How much sky reaches each point of the crown: leaf area binned into voxels, then marched down from the zenith and
    eight slanting directions. Used to thin the leaves in the dark interior and as the ambient occlusion in vertex colour."""

    def __init__(self, pts, area, voxel=0.5, k=0.5, pad=1.5):
        self.vox = voxel
        self.lo = pts.min(0) - pad
        n = np.ceil((pts.max(0) + pad - self.lo) / voxel).astype(int) + 1
        self.n = n
        ijk = np.clip(((pts - self.lo) / voxel).astype(int), 0, n - 1)
        rho = np.zeros(n)
        np.add.at(rho, (ijk[:, 0], ijk[:, 1], ijk[:, 2]), area)
        rho /= voxel ** 3
        for ax in range(3):                                  # a small blur: leaves are not points
            rho = (np.roll(rho, 1, ax) + 2.0 * rho + np.roll(rho, -1, ax)) / 4.0
        self.rho = rho
        acc = np.zeros(n)
        wsum = 0.0
        for dx, dy, w in [(0, 0, 1.0)] + [(a, b, 0.55) for a in (-1, 0, 1) for b in (-1, 0, 1) if (a, b) != (0, 0)]:
            step = voxel * math.sqrt(1 + dx * dx + dy * dy)
            T = np.ones((n[0], n[1]))
            for z in range(n[2] - 1, -1, -1):
                tau = k * rho[:, :, z] * step
                acc[:, :, z] += w * T * np.exp(-0.5 * tau)
                T = T * np.exp(-tau)
                if dx or dy:
                    S2 = np.ones_like(T)
                    S2[max(dx, 0):n[0] + min(dx, 0), max(dy, 0):n[1] + min(dy, 0)] = T[max(-dx, 0):n[0] + min(-dx, 0), max(-dy, 0):n[1] + min(-dy, 0)]
                    T = S2
            wsum += w
        self.L = acc / wsum

    def at(self, P):
        x = (np.asarray(P, np.float64) - self.lo) / self.vox - 0.5
        i0 = np.floor(x).astype(int)
        f = x - i0
        out = np.zeros(len(P))
        for dx in (0, 1):
            for dy in (0, 1):
                for dz in (0, 1):
                    ii = np.clip(i0 + (dx, dy, dz), 0, self.n - 1)
                    w = (f[:, 0] if dx else 1 - f[:, 0]) * (f[:, 1] if dy else 1 - f[:, 1]) * (f[:, 2] if dz else 1 - f[:, 2])
                    out += w * self.L[ii[:, 0], ii[:, 1], ii[:, 2]]
        return out


# ================================================================ leaves

def leaf_sites(levels, F, rng):
    """Where leaves grow: positions along the leafy orders, crowded toward the shoot tips. Returns a dict of arrays."""
    pos, tan, sway, grp, idx = [], [], [], [], []
    for li, per_m in F["on"].items():
        lv = levels[li]
        L = lv.length
        x = L * per_m
        if F.get("tip_tuft") and li == len(levels) - 1:       # a rosette at the end of every shoot
            x = x + F["tip_tuft"]
        n = np.floor(x + rng.random(len(L))).astype(np.int64)
        n[lv.dead] = 0
        tot = int(n.sum())
        pid = np.repeat(np.arange(len(L)), n)
        first = np.cumsum(n) - n
        i = np.arange(tot) - first[pid]
        t0 = F.get("from_", 0.15)
        t = t0 + (1.0 - t0) * ((i + rng.random(tot)) / np.maximum(n[pid], 1)) ** F.get("tipward", 0.7)
        p, tg, _g, j = _on_parent(lv, pid, t)
        pos.append(p); tan.append(tg)
        m = lv.P.shape[1] - 1
        sway.append(lv.sway[pid, np.minimum(j + 1, m)])
        grp.append(ancestors(levels, li, min(F.get("tint_level", 2), li))[pid])
        idx.append(i)
    return {"pos": np.concatenate(pos), "tan": np.concatenate(tan), "sway": np.concatenate(sway), "grp": np.concatenate(grp),
            "i": np.concatenate(idx)}


def leaf_mesh(sites, at, F, rng, env, light=None, keep=None):
    """Leaf geometry at the sites: one polygon per leaf, cut to a photographed leaf's outline, facing the light.
    Returns (verts, tris, loop_uv, colors, normals)."""
    sel = np.arange(len(sites["pos"])) if keep is None else np.nonzero(keep)[0]
    pos, tan, sway, grp, ii = sites["pos"][sel], sites["tan"][sel], sites["sway"][sel], sites["grp"][sel], sites["i"][sel]
    N = len(pos)
    els = at["els"]
    k = len(els[0]["f"])
    nv = 2 + 2 * k
    def per_piece(key):                                       # a sheet may hold more or fewer pieces than the recipe expects
        v = list(F.get(key) or [])[:len(els)]
        return np.asarray(v + [1.0] * (len(els) - len(v)), np.float64)
    w_el = per_piece("weights")
    if w_el.sum() <= 0:
        w_el[:] = 1.0
    e = rng.choice(len(els), N, p=w_el / w_el.sum())
    EF = np.stack([el["f"] for el in els])[e]                 # (N, k)
    EL = np.stack([el["wl"] for el in els])[e]
    ER = np.stack([el["wr"] for el in els])[e]
    EUV = np.stack([el["uv"] for el in els])[e]               # (N, nv, 2)
    flip = rng.random(N) < 0.5                                # mirror half of them: twice the variety
    wide = F.get("widen", 1.0)
    EL2 = np.where(flip[:, None], ER, EL) * wide
    ER2 = np.where(flip[:, None], EL, ER) * wide
    if "strip" in F:                                          # needles: a spindle of fixed half-width (in piece lengths), not the photographed outline
        EL2 = np.ones_like(EL2) * np.asarray(F["strip"], np.float64)[None, :]
        ER2 = EL2.copy()
    order = np.arange(nv)
    mirror = np.concatenate([[0], np.arange(nv - 1, k + 1, -1), [k + 1], np.arange(k, 0, -1)])
    EUV = np.where(flip[:, None, None], EUV[:, mirror], EUV[:, order])
    # the leaf's own axes
    u, v = _frame(tan)
    mode = F.get("phyllo", "spiral")
    if mode == "planar":
        phi = np.where(ii % 2 == 0, 1.0, -1.0) * (math.pi / 2) + rng.normal(0, 0.35, N)
    else:
        phi = ii * GOLDEN + rng.uniform(0, 6.28, N)
    ang = np.radians(rng.normal(F.get("angle", 55.0), F.get("angle_jit", 16.0), N))
    a = np.cos(ang)[:, None] * tan + np.sin(ang)[:, None] * (np.cos(phi)[:, None] * u + np.sin(phi)[:, None] * v)
    outw = pos - env.centre
    outw[:, 2] *= 0.35
    outw = nrm(outw)
    a = nrm(a + UP * F.get("lift", 0.0) + outw * F.get("out", 0.25))
    ref = nrm(UP + outw * F.get("face_out", 0.45))
    n0 = nrm(ref - a * (ref * a).sum(1, keepdims=True))
    psi = rng.normal(0, math.radians(F.get("roll", 32.0)), N)
    n = n0 * np.cos(psi)[:, None] + np.cross(a, n0) * np.sin(psi)[:, None]
    w = np.cross(a, n)
    ln = F["size"] * rng.uniform(*F.get("size_var", (0.72, 1.12)), N) * np.where(rng.random(N) < 0.12, 0.7, 1.0)
    if "el_size" in F:
        ln = ln * per_piece("el_size")[e]
    fold = rng.normal(F.get("fold", 0.18), 0.12, N)
    curl = rng.normal(F.get("curl", 0.16), 0.10, N)
    base = pos + a * F.get("stalk", 0.006)
    V = np.zeros((N, nv, 3))
    NR = np.zeros((N, nv, 3))
    V[:, 0] = base
    V[:, k + 1] = base + a * ln[:, None] - n * (curl * ln)[:, None]
    NR[:, 0] = n
    NR[:, k + 1] = nrm(n + a * curl[:, None])
    for s in range(k):
        along = a * (EF[:, s] * ln)[:, None] - n * (curl * ln * EF[:, s] ** 2)[:, None]
        wr, wl = (ER2[:, s] * ln)[:, None], (EL2[:, s] * ln)[:, None]
        V[:, 1 + s] = base + along + w * wr + n * (fold[:, None] * wr)
        V[:, nv - 1 - s] = base + along - w * wl + n * (fold[:, None] * wl)
        NR[:, 1 + s] = nrm(n - w * fold[:, None] * 1.2)
        NR[:, nv - 1 - s] = nrm(n + w * fold[:, None] * 1.2)
    if k == 1:
        tl = [(0, 1, 2), (0, 2, 3)]
    else:
        tl = [(0, 1, nv - 1)] + [x for j in range(1, k) for x in ((j, j + 1, nv - 1 - j), (j, nv - 1 - j, nv - j))] + [(k, k + 1, k + 2)]
    tl = np.asarray(tl, np.int64)
    T = (np.arange(N)[:, None, None] * nv + tl[None, :, :]).reshape(-1, 3)
    nb = F.get("normal_blend", 0.3)                           # lean the shading normal on the crown's: less glitter
    if nb:
        NR = nrm(NR * (1.0 - nb) + nrm(outw + UP * 0.5)[:, None, :] * nb)
    if F.get("normal_up"):                                    # ground cover shades like the ground it stands on
        NR = nrm(NR * (1.0 - F["normal_up"]) + UP[None, None, :] * F["normal_up"])
    # colour: sky light x a small tint per bough x a little per leaf; alpha = sway
    ao = np.ones(N) if light is None else light.at(pos)
    floor = F.get("ao_floor", 0.34)
    val = floor + (1.0 - floor) * np.clip(ao, 0.0, 1.0) ** F.get("ao_gamma", 0.8)
    g = np.random.default_rng(int(rng.integers(1 << 30)))
    tint_tab = 1.0 + g.normal(0, F.get("tint_var", 0.05), (int(grp.max()) + 2, 3)) * np.array([1.0, 0.6, 1.0])
    rgb = tint_tab[grp] * (val * rng.uniform(0.88, 1.0, N))[:, None]
    C = np.zeros((N, nv, 4))
    C[:, :, :3] = rgb[:, None, :]
    sb = np.clip(np.maximum(sway, F.get("sway_min", 0.55)), 0.0, 1.0)
    fprof = np.concatenate([[0.0], EF.mean(0), [1.0], EF.mean(0)[::-1]])
    if F.get("root_dark"):                                    # ground cover: dark at the root, in its own shade
        C[:, :, :3] *= (F["root_dark"] + (1.0 - F["root_dark"]) * fprof ** 0.7)[None, :, None]
    C[:, :, 3] = sb[:, None] + (1.0 - sb[:, None]) * np.concatenate([[0.0], EF.mean(0), [1.0], EF.mean(0)[::-1]])[None, :]
    UV = EUV.reshape(-1, 2)[T.ravel()]
    # the "Leaf" UV layer: u = a random number per leaf (shed leaves by it), v = a random number per bough (colour, wind phase)
    bough = (np.sin(grp * 12.9898 + 4.1) * 43758.5453) % 1.0
    U1 = np.repeat(np.stack([rng.random(N), bough], 1), nv, 0)[T.ravel()]
    return V.reshape(-1, 3), T, UV, C.reshape(-1, 4), NR.reshape(-1, 3), U1


# ================================================================ meshing the wood

def _subdivide(P):
    """Four-point interpolating subdivision along each polyline: (nb, m, 3) -> (nb, 2m - 1, 3)."""
    a = np.concatenate([2 * P[:, :1] - P[:, 1:2], P, 2 * P[:, -1:] - P[:, -2:-1]], 1)
    mid = (-a[:, :-3] + 9 * a[:, 1:-2] + 9 * a[:, 2:-1] - a[:, 3:]) / 16.0
    out = np.zeros((P.shape[0], 2 * P.shape[1] - 1) + P.shape[2:])
    out[:, 0::2] = P
    out[:, 1::2] = mid
    return out


def _lin2(X):
    out = np.zeros((X.shape[0], 2 * X.shape[1] - 1))
    out[:, 0::2] = X
    out[:, 1::2] = 0.5 * (X[:, :-1] + X[:, 1:])
    return out


def wood_arrays(levels, S, rng, light=None, tile_m=0.8):
    """Tubes along every branch: (verts, tris, loop_uv, colors, normals). Each branch is rings of `sides` vertices that
    close to a point at its tip; thick orders are smoothed first; the trunk gets its root flare and buttresses."""
    parts = []
    T0 = S["trunk"]
    r_trunk = float(levels[0].R[0, 1])
    for lv in levels:
        li = lv.li
        LS = T0 if li == 0 else S["levels"][li - 1]
        if LS.get("nomesh"):                                  # needle shoots of an evergreen: never seen bare
            continue
        sides = LS.get("sides", 3)
        P, R, SW = lv.P, lv.R, lv.sway
        if li > 0:                                            # the joint: start inside the parent, with a collar
            par = levels[li - 1]
            m = par.P.shape[1] - 1
            jj = np.minimum((lv.t * m).astype(np.int64), m - 1)
            rp = par.R[lv.par, jj]
            R = np.minimum(R, (rp * 0.86)[:, None])
        for _ in range(LS.get("smooth", 0)):
            P, R, SW = _subdivide(P), _lin2(R), _lin2(SW)
        if li > 0 and sides >= 5:
            R = R.copy()
            R[:, 0] *= 1.28
            R[:, 1] *= 1.06
        nb, m = P.shape[:2]
        tan = nrm(np.gradient(P, axis=1))
        ref = np.where(np.abs(tan[:, 0, 2:3]) > 0.92, np.array([[1.0, 0.0, 0.0]]), UP[None, :])
        Nf = np.zeros_like(P)
        for j in range(m):
            ref = nrm(ref - tan[:, j] * (ref * tan[:, j]).sum(1, keepdims=True))
            Nf[:, j] = ref
        Bf = np.cross(tan, Nf)
        ang = np.linspace(0, 2 * math.pi, sides, endpoint=False)
        ca, sa = np.cos(ang), np.sin(ang)
        rad = ca[None, None, :, None] * Nf[:, :, None, :] + sa[None, None, :, None] * Bf[:, :, None, :]     # (nb, m, sides, 3)
        rr = np.repeat(R[:, :, None], sides, 2)
        if li == 0 and T0.get("flare", 0) > 0:
            z = np.maximum(P[:, :, 2], -0.3)
            f = T0["flare"] * np.exp(-np.maximum(z, 0.0) / T0.get("flare_h", 0.5))
            lob = np.zeros(sides)
            nbut = T0.get("buttress", 5)
            for b in range(nbut):
                ph = (b + rng.uniform(-0.25, 0.25)) * 2 * math.pi / nbut
                lob = np.maximum(lob, np.clip(np.cos(ang - ph), 0, 1) ** rng.uniform(2.5, 5.0) * rng.uniform(0.6, 1.0))
            rr = rr * (1.0 + f[:, :, None] * (0.25 + 0.75 * lob[None, None, :]))
        if sides >= 6:                                        # thick wood is never round
            q = P[:, :, None, :] + rad * rr[..., None]
            wob = (np.sin(q[..., 0] * 5.1 + q[..., 2] * 1.7 + li) + np.sin(q[..., 1] * 4.3 - q[..., 2] * 2.3 + 1.3) + np.sin((q[..., 0] + q[..., 1]) * 9.0 + q[..., 2] * 3.1)) / 3.0
            rr = rr * (1.0 + LS.get("wobble", 0.07) * wob)
        ring = P[:, :, None, :] + rad * rr[..., None]
        nr = m - 1                                            # rings; the last point is the apex
        vb = nr * sides + 1
        V = np.concatenate([ring[:, :nr].reshape(nb, nr * sides, 3), P[:, -1:, :]], 1)
        NR = np.concatenate([rad[:, :nr].reshape(nb, nr * sides, 3), tan[:, -1:, :]], 1)
        seg = np.linalg.norm(np.diff(P, axis=1), axis=2)
        vv = (np.concatenate([np.zeros((nb, 1)), np.cumsum(seg, 1)], 1) + lv.G[:, :1]) / tile_m + rng.uniform(0, 1, (nb, 1)) * (li > 0)
        nu = np.maximum(1, np.round(2 * math.pi * R[:, 0] / tile_m))
        base = (np.arange(nb) * vb)[:, None, None]
        tris, uvs = [], []
        if nr > 1:
            j, i = np.meshgrid(np.arange(nr - 1), np.arange(sides), indexing="ij")
            i2 = (i + 1) % sides
            a_, b_, c_, d_ = j * sides + i, j * sides + i2, (j + 1) * sides + i2, (j + 1) * sides + i
            t1 = np.stack([a_, b_, c_], -1).reshape(-1, 3)
            t2 = np.stack([a_, c_, d_], -1).reshape(-1, 3)
            tris.append((base + np.concatenate([t1, t2], 0)[None]).reshape(-1, 3))
            u0 = (i / sides)[None] * nu[:, None, None]
            u1 = ((i + 1) / sides)[None] * nu[:, None, None]
            v0 = vv[:, :nr - 1][:, :, None] + 0 * u0
            v1 = vv[:, 1:nr][:, :, None] + 0 * u0
            q1 = np.stack([np.stack([u0, v0], -1), np.stack([u1, v0], -1), np.stack([u1, v1], -1)], -2).reshape(nb, -1, 3, 2)
            q2 = np.stack([np.stack([u0, v0], -1), np.stack([u1, v1], -1), np.stack([u0, v1], -1)], -2).reshape(nb, -1, 3, 2)
            uvs.append(np.concatenate([q1, q2], 1).reshape(-1, 2))
        ti = np.arange(sides)
        cap = np.stack([(nr - 1) * sides + ti, (nr - 1) * sides + (ti + 1) % sides, np.full(sides, nr * sides)], 1)
        tris.append((base + cap[None]).reshape(-1, 3))
        uc0 = (ti / sides)[None] * nu[:, None]
        uc1 = ((ti + 1) / sides)[None] * nu[:, None]
        va = vv[:, nr - 1][:, None] + 0 * uc0
        vt = vv[:, nr][:, None] + 0 * uc0
        uvs.append(np.stack([np.stack([uc0, va], -1), np.stack([uc1, va], -1), np.stack([0.5 * (uc0 + uc1), vt], -1)], -2).reshape(-1, 2))
        SWv = np.concatenate([np.repeat(SW[:, :nr], sides, 1), SW[:, -1:]], 1)
        Rv = np.concatenate([np.repeat(R[:, :nr], sides, 1), R[:, -1:]], 1)
        V = V.reshape(-1, 3)
        NRf = NR.reshape(-1, 3)
        ao = np.ones(len(V)) if light is None else light.at(V)
        floor = S.get("wood_ao_floor", 0.45)
        val = floor + (1.0 - floor) * np.clip(ao, 0, 1) ** 0.7
        val = val * (0.6 + 0.4 * np.clip(V[:, 2] / 0.5, 0.0, 1.0))        # the foot of the trunk sits in the grass
        rgb = np.repeat(val[:, None], 3, 1)
        thick = np.clip((Rv.ravel() - 0.02) / 0.10, 0.0, 1.0)
        tw = np.asarray(S.get("twig_tint", (0.80, 0.74, 0.70)))
        rgb = rgb * (tw[None, :] * (1 - thick[:, None]) + thick[:, None])
        north = np.clip(NRf[:, 1] * 0.8 + 0.25 + 0.3 * np.sin(V[:, 2] * 1.3 + V[:, 0] * 2.1), 0.0, 1.0) * thick      # algae on the north side
        alg = np.asarray(S.get("algae", (0.80, 0.98, 0.72)))
        rgb = rgb * (1.0 + (alg[None, :] - 1.0) * north[:, None] * S.get("algae_amount", 0.8))
        if S.get("base_tint"):
            bh, bc = S["base_tint"]
            kb = np.clip(1.0 - V[:, 2] / bh, 0.0, 1.0) ** 0.7 * thick
            rgb = rgb * (1.0 + (np.asarray(bc)[None, :] - 1.0) * kb[:, None])
        dead = np.repeat(lv.dead, vb)
        rgb[dead] = rgb[dead] * np.array([1.12, 1.1, 1.08])
        C = np.concatenate([rgb, SWv.reshape(-1, 1)], 1)
        parts.append((V, np.concatenate(tris, 0), np.concatenate(uvs, 0), C, NRf))
    return merge(parts)


# ================================================================ whole trees

NOTES_WOOD = ("{sp}: trunk, limbs, branches and twigs, {levels} orders of branching; winter shows this alone. Vertex colour RGB = sky light "
              "reaching the bark (multiply into base colour), A = wind sway (0 at the trunk, 1 at the twig tips).")
NOTES_FOL = ("{n} real {what} as opaque geometry cut to photographed outlines ({tri} triangles each); no alpha mask needed. Two-sided. "
             "UV1 ('Leaf'): u = a random number per leaf (shed or keep leaves by it), v = a random number per bough. "
             "Vertex colour RGB = sky light through the crown x a small tint per bough (multiply into base colour; the inside of the crown is "
             "darker), A = wind sway (0.55 or more at the stalk, 1 at the leaf tip). Base colour is early-summer green: shift hue for the season.")


def have(name):
    """Is this photograph in art/2d/flora yet? (Image jobs can stop on the subscription's usage limit.)"""
    return os.path.exists(os.path.join(SRC, name, name + ".png"))


def _atlas_for(F):
    name = F["atlas"] if have(F["atlas"]) else F.get("fallback")
    if name is None:
        return None
    if name != F["atlas"]:
        print(f"flora: {F['atlas']} is not generated yet: using {name} in its place")
    return atlas(name, key=F.get("key", "magenta") if name == F["atlas"] else "magenta", stations=F.get("stations", (0.5,)), gain=F.get("gain", (1.0, 1.0, 1.0)),
                 sat=F.get("sat", 1.0), blade=F.get("blade", 0.16), pick=F.get("pick") if name == F["atlas"] else None, tag=F.get("tag", ""))


def _bark_for(B):
    name = B["src"] if have(B["src"]) else B.get("fallback", "bark_oak")
    return bark(name, tile_m=B.get("tile_m", 0.8), gain=B.get("gain", (1.0, 1.0, 1.0)), sat=B.get("sat", 1.0), normal=B.get("normal", 1.5),
                tag=B.get("tag", "") if name == B["src"] else B.get("tag", "") + "_fb")


def tree_arrays(S, seed, offset=(0.0, 0.0, 0.0), yaw=0.0, sway_scale=1.0):
    """Grows one plant and returns its geometry as arrays: {"wood", "foliage", "blossom" (each (verts, tris, loop_uv, colors,
    normals) or None), "atlas", "bark", ...}. offset and yaw place it (hedges and thickets are many plants in one mesh)."""
    rng = np.random.default_rng(seed * 104729 + 7)
    levels, env, facts = grow(S, seed)
    F = S["leaves"]
    if not have(F["atlas"]) and "alt" in F:                   # the photograph is not there yet: the stand-in recipe
        print(f"flora: {F['atlas']} is not generated yet: using the stand-in recipe ({F['alt']['atlas']})")
        F = {**F, **F["alt"]}
    at = _atlas_for(F)
    sites = leaf_sites(levels, F, rng)
    el_area = float(np.mean([0.5 * (e["wl"].max() + e["wr"].max()) for e in at["els"]])) * F["size"] ** 2 * 0.62 * F.get("widen", 1.0)
    if "strip" in F:
        el_area = float(np.max(F["strip"])) * F["size"] ** 2 * F.get("area_gain", 1.0)
    vox = S.get("voxel", 0.5)
    light = Light(sites["pos"], np.full(len(sites["pos"]), el_area), voxel=vox, k=F.get("k", 0.5))
    lt = light.at(sites["pos"])
    l0, l1 = F.get("shade", (0.05, 0.30))
    keep = rng.random(len(lt)) < np.clip((lt - l0) / (l1 - l0), F.get("min_keep", 0.04), 1.0)
    if F.get("patchy"):                                       # whole boughs thinner than others
        g = np.random.default_rng(seed + 5).uniform(1.0 - F["patchy"], 1.0, int(sites["grp"].max()) + 2)
        keep &= rng.random(len(lt)) < g[sites["grp"]]
    light = Light(sites["pos"][keep], np.full(int(keep.sum()), el_area), voxel=vox, k=F.get("k", 0.5))
    fv = leaf_mesh(sites, at, F, rng, env, light, keep)
    nkept = int(keep.sum())
    for F2 in S.get("leaves_more", ()):                       # a second kind of piece from the same photograph (a pine's needle fringe)
        F2 = {**F, **F2}
        s2 = leaf_sites(levels, F2, rng)
        k2 = rng.random(len(s2["pos"])) < np.clip((light.at(s2["pos"]) - l0) / (l1 - l0), F2.get("min_keep", 0.04), 1.0)
        fv = merge([fv, leaf_mesh(s2, _atlas_for(F2), F2, rng, env, light, k2)])      # its own outline polygons, the same image
        nkept += int(k2.sum())
    btex = _bark_for(S["bark"])
    wv = wood_arrays(levels, S, rng, light, tile_m=btex["tile_m"])
    out = {"wood": wv, "foliage": fv, "blossom": None, "atlas": at, "bark": btex, "levels": levels, "env": env, "light": light, "facts": facts,
           "leaves": nkept, "sites": len(lt), "blossom_atlas": None, "F": F}
    Bl = S.get("blossom")
    if Bl:
        bat = _atlas_for(Bl)
        if bat is not None:
            bs = leaf_sites(levels, Bl, rng)
            bl = light.at(bs["pos"])
            bkeep = rng.random(len(bl)) < np.clip((bl - 0.12) / 0.3, 0.0, 1.0) * Bl.get("share", 0.8)
            g = np.random.default_rng(seed + 9).uniform(0.25, 1.0, int(bs["grp"].max()) + 2)          # blossom comes in drifts, bough by bough
            bkeep &= rng.random(len(bl)) < g[bs["grp"]]
            out["blossom"] = leaf_mesh(bs, bat, Bl, rng, env, light, bkeep)
            out["blossom_atlas"] = bat
    if yaw or any(offset):
        c, s_ = math.cos(yaw), math.sin(yaw)
        rot = np.array([[c, -s_, 0.0], [s_, c, 0.0], [0.0, 0.0, 1.0]])
        for key in ("wood", "foliage", "blossom"):
            if out[key] is not None:
                v, t, uv, col, n = out[key][:5]
                out[key] = (v @ rot.T + np.asarray(offset), t, uv, col, n @ rot.T) + tuple(out[key][5:])
    if sway_scale != 1.0:
        for key in ("wood", "foliage", "blossom"):
            if out[key] is not None:
                out[key][3][:, 3] *= sway_scale
    return out


def build_tree(S, seed, tid):
    """One tree from a species table: {"id", "wood", "foliage", ...} with both meshes on the same origin."""
    A = tree_arrays(S, seed)
    F = A["F"]
    fv, wv, facts, levels = A["foliage"], A["wood"], A["facts"], A["levels"]
    fol = tri_mesh(tid + "_foliage", *fv, mat=leaf_material(S["slot_leaf"], A["atlas"], rough=F.get("rough", 0.48), through=F.get("through", 0.38)))
    wood = tri_mesh(tid + "_wood", *wv, mat=bark_material(S["slot_bark"], A["bark"]))
    nleaf = A["leaves"]
    tri_per = len(fv[1]) // max(nleaf, 1)
    what = F.get("what", "leaves")
    out = {"id": tid, "species": S["species"], "wood": wood, "foliage": fol, "evergreen": S.get("evergreen", False), "levels": levels, "env": A["env"],
           "light": A["light"], "height": facts["H"], "leaves": nleaf,
           "notes": NOTES_WOOD.format(sp=S["species"], levels=len(levels) - 1),
           "notes_foliage": NOTES_FOL.format(n=nleaf, tri=tri_per, what=what) + (" Evergreen: keep it in winter." if S.get("evergreen") else "")}
    if A["blossom"] is not None:
        Bl = S["blossom"]
        out["blossom"] = tri_mesh(tid + "_blossom", *A["blossom"], mat=leaf_material(S["slot_leaf"] + "_blossom", A["blossom_atlas"], rough=0.6, through=0.5,
                                                                                    through_tint=(1.0, 0.96, 0.9)))
        out["notes_blossom"] = ("Spring blossom: real flower clusters as opaque geometry cut to photographed outlines, on the spur tips, in drifts bough by "
                                "bough. Show it in spring together with the foliage (thin the foliage a little then); hide it otherwise. Vertex colour as the foliage.")
    print(f"{tid}: H {facts['H']:.1f} m, crown R {facts['R']:.1f} m, branches per order {facts['counts']}, pipe exponent {facts['exponent']:.2f}, "
          f"trunk r {levels[0].R[0, 1]:.2f}, {what} {nleaf} of {A['sites']} sites, wood {len(wv[1])} tris, foliage {len(fv[1])} tris"
          + (f", blossom {len(A['blossom'][1])} tris" if A["blossom"] is not None else ""))
    return out


def export_tree(tree, extra=None):
    """Exports <id>_wood (the root: carries the foliage part and the tree's facts) and <id>_foliage (and _blossom)."""
    export_mode(True)
    tid = tree["id"]
    wood, fol = tree["wood"], tree.get("foliage")
    lo, hi = shapes.bounds([o for o in (wood, fol) if o])
    facts = {"tree": tid, "species": tree.get("species"), "evergreen": bool(tree.get("evergreen", False)),
             "height": round(float(hi.z), 2), "crown_width": round(float(max(hi.x - lo.x, hi.y - lo.y)), 2), "leaves": tree.get("leaves")}
    facts.update(extra or {})
    parts = []
    for key in ("foliage", "blossom"):
        ob = tree.get(key)
        if ob is None:
            continue
        pid = f"{tid}_{key}"
        part = {"mesh": pid, "kind": "foliage", "at": [0, 0, 0]}
        if key == "blossom":
            part["season"] = "spring"
        parts.append(part)
        wb.export_asset(ob, pid, "nature", vertex_color="ACTIVE", ground=False, strict=False,
                        notes=tree.get("notes_" + key, ""), extra={"part_of": f"{tid}_wood", "kind": "foliage", **facts})
    wlo, whi = shapes.bounds([wood])
    centred = max(abs((wlo.x + whi.x) / 2), abs((wlo.y + whi.y) / 2)) <= 0.08 * max(whi.x - wlo.x, whi.y - wlo.y)
    wb.export_asset(wood, f"{tid}_wood", "nature", parts=parts, vertex_color="ACTIVE", ground=centred, strict=False,
                    anchors=tree.get("anchors"), notes=tree.get("notes", ""), extra=facts)
    export_mode(False)


def export_simple(asset):
    """Exports a one-mesh asset ({"id", "mesh", ...}) with vertex colours."""
    export_mode(True)
    wb.export_asset(asset["mesh"], asset["id"], "nature", vertex_color="ACTIVE", ground=True, strict=False, anchors=asset.get("anchors"),
                    notes=asset.get("notes", ""), extra=asset.get("extra"))
    export_mode(False)


def centre_xy(ob):
    """Moves a mesh so the middle of its bounding box is over the origin (the contract's footprint centre)."""
    me = ob.data
    v = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", v)
    v = v.reshape(-1, 3)
    v[:, :2] -= (v[:, :2].min(0) + v[:, :2].max(0)) / 2.0
    me.vertices.foreach_set("co", v.ravel())
    me.update()
    return ob


def place(ob, x, y, yaw=0.0, scale=1.0, z=0.0):
    """A linked copy of an object at (x, y), for review scenes."""
    from mathutils import Matrix
    d = ob.copy()
    bpy.context.scene.collection.objects.link(d)
    d.hide_render = False
    d.matrix_world = Matrix.Translation((x, y, z)) @ Matrix.Rotation(yaw, 4, "Z") @ Matrix.Scale(scale, 4)
    return d
