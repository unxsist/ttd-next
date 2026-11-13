"""Rolling stock helpers on top of lib.shapes: the things every vehicle in this folder is built from.

    plate()        a closed slab from a 2D outline, with real chamfers and with the livery's lining cut INTO its face as
                   concentric rings of faces (no decals, no overlapping geometry: lining is crisp at any zoom)
    revolve()      a surface of revolution around X, Y or Z from an (r, t) profile; paint() recolours bands of it
    tube()         handrails and pipes along a filleted path
    wheel(), wheelset()   spoked wheels with tyre, flange, rim, boss, crank and balance weight
    side_rod()     fluted coupling and connecting rods
    buffer(), draw_hook(), axlebox()   the standard fittings from standards.py
    studs()        rivet and bolt heads, hundreds in one mesh

Conventions: everything is built directly in vehicle coordinates (metres, nose at -Y, z = 0 at rail top) with identity object
transforms, so nothing depends on depsgraph updates. Slots are the names in standards.MATERIALS.
"""
import math
import os
import sys

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, ".."), HERE):
    if p not in sys.path:
        sys.path.insert(0, p)

import lib  # noqa: E402
from lib import compat, shapes, uv  # noqa: E402
import standards as S  # noqa: E402


# ---------------------------------------------------------------- scene and materials

def material(slot):
    """The shared material of a livery slot: a plain Principled the glTF exporter reads as factors."""
    m = bpy.data.materials.get(slot)
    if m is not None and m.get("rs"):
        return m
    if m is None:
        m = bpy.data.materials.new(slot)
    col, rough, metal = S.MATERIALS[slot]
    m.use_nodes = True
    m.use_backface_culling = True
    m.diffuse_color = (*col, 1.0)
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*col, 1.0)
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Metallic"].default_value = metal
    if slot.startswith("emit_"):
        bsdf.inputs["Emission Color"].default_value = (*col, 1.0)
        bsdf.inputs["Emission Strength"].default_value = 6.0
    if slot.startswith("glass_"):
        bsdf.inputs["Alpha"].default_value = 0.28
        try:
            m.surface_render_method = "BLENDED"
        except Exception:  # noqa: BLE001
            pass
    m["rs"] = 1
    return m


def init():
    """An empty scene with every livery material in it. The first line of every builder script."""
    lib.reset()
    for slot in S.MATERIALS:
        material(slot)


def use_vertex_colours(on=True):
    """Review renders only: makes every livery material multiply its colour by the mesh's "Color" attribute, the way the
    game's master materials will (contract: vertex colour RGB multiplies base colour). The exported materials stay plain
    factors, so call this AFTER exporting."""
    for m in bpy.data.materials:
        if not m.get("rs") or m.name.startswith(("emit_", "glass_")):
            continue
        nt = m.node_tree
        bsdf = nt.nodes.get("Principled BSDF")
        for l in list(bsdf.inputs["Base Color"].links):
            nt.links.remove(l)
        if not on:
            continue
        col, _, _ = S.MATERIALS[m.name]
        attr = nt.nodes.get("rs_vc") or nt.nodes.new("ShaderNodeVertexColor")
        attr.name = "rs_vc"
        attr.layer_name = "Color"
        mix = nt.nodes.get("rs_mix") or nt.nodes.new("ShaderNodeMix")
        mix.name = "rs_mix"
        mix.data_type = "RGBA"
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        mix.inputs[7].default_value = (*col, 1.0)
        nt.links.new(attr.outputs["Color"], mix.inputs[6])
        nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])


def set_tone(ob, tone):
    """Marks a piece as a shade darker than its neighbours (0 = none, 0.1 = ten per cent): a float point attribute "tone"
    that kit.weather() multiplies into the vertex colour. It gives separate boards their own age without a texture."""
    me = ob.data
    a = me.attributes.get("tone") or me.attributes.new("tone", "FLOAT", "POINT")
    a.data.foreach_set("value", np.full(len(me.vertices), float(tone), np.float32))
    return ob


def white_vertex_colour(ob):
    """Gives a mesh a white "Color" attribute if it has none (so materials that multiply by it stay unchanged)."""
    me = ob.data
    if "Color" not in me.color_attributes:
        ca = me.color_attributes.new("Color", "FLOAT_COLOR", "POINT")
        ca.data.foreach_set("color", np.ones(len(me.vertices) * 4, np.float32))
    me.color_attributes.active_color = me.color_attributes["Color"]
    return ob


def set_slot(ob, slot):
    material(slot)
    shapes.set_material(ob, slot)
    return ob


def paint(ob, slot, where):
    """Gives the faces picked by where(centres (N, 3), normals (N, 3)) -> bool array the slot `slot`."""
    me = ob.data
    n = len(me.polygons)
    if not n:
        return ob
    C = np.empty(n * 3, np.float32)
    N = np.empty(n * 3, np.float32)
    me.polygons.foreach_get("center", C)
    me.polygons.foreach_get("normal", N)
    mask = np.asarray(where(C.reshape(-1, 3), N.reshape(-1, 3)), bool)
    if not mask.any():
        return ob
    names = [m.name if m else "" for m in me.materials]
    if slot in names:
        idx = names.index(slot)
    else:
        me.materials.append(material(slot))
        idx = len(names)
    mi = np.empty(n, np.int32)
    me.polygons.foreach_get("material_index", mi)
    mi[mask] = idx
    me.polygons.foreach_set("material_index", mi)
    me.update()
    return ob


def prune_slots(ob):
    """Drops material slots no face uses (the contract refuses unused slots)."""
    me = ob.data
    n = len(me.polygons)
    mi = np.empty(n, np.int32)
    me.polygons.foreach_get("material_index", mi)
    used = sorted(set(mi.tolist()))
    keep = [me.materials[i] for i in used]
    remap = {old: new for new, old in enumerate(used)}
    mi = np.array([remap[i] for i in mi.tolist()], np.int32)
    me.materials.clear()
    for m in keep:
        me.materials.append(m)
    me.polygons.foreach_set("material_index", mi)
    me.update()
    return ob


# ---------------------------------------------------------------- object plumbing

def mesh(name, verts, faces, slot, part=None, smooth=True, face_slots=None):
    """A mesh object from arrays, in vehicle coordinates. face_slots: one slot name per face, for multi-slot pieces."""
    material(slot)
    ob = shapes.from_arrays(name, verts, faces, None, slot, part or name, smooth)
    if face_slots is not None:
        names = [slot]
        idx = []
        for s in face_slots:
            s = s or slot
            if s not in names:
                names.append(s)
                ob.data.materials.append(material(s))
            idx.append(names.index(s))
        ob.data.polygons.foreach_set("material_index", idx)
        ob.data.update()
    return ob


def xf(ob, M):
    ob.data.transform(M)
    ob.data.update()
    return ob


def move(ob, x=0.0, y=0.0, z=0.0):
    return xf(ob, Matrix.Translation((x, y, z)))


def rot(ob, axis, deg, about=(0, 0, 0)):
    a = Vector(about)
    return xf(ob, Matrix.Translation(a) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-a))


def mirror_x(ob, name=None, part=None):
    """A copy mirrored through the track centre plane (x -> -x), normals kept outward."""
    d = shapes.duplicate(ob, name or (ob.name + "_m"))
    d["part"] = part or ob.get("part") or ob.name
    d.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
    d.data.flip_normals()
    d.data.update()
    return d


def both(ob):
    """[ob, its mirror]: for everything that exists on both sides."""
    return [ob, mirror_x(ob)]


def recalc(ob):
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    return ob


def sharp(ob, angle=32.0):
    """Smooth shading with hard edges above `angle` degrees: bevels stay crisp, curves stay round."""
    ob.data.shade_smooth()
    ob.data.set_sharp_from_angle(angle=math.radians(angle))
    return ob


def join(objs, name, part=None):
    objs = [o for o in objs if o is not None]
    return shapes.join(objs, name, part or name)


# ---------------------------------------------------------------- 2D outlines

def arc(cx, cy, r, a0, a1, n=16, endpoint=True):
    """Points on a circle from angle a0 to a1 (degrees, counter-clockwise positive), as smooth 2-tuples."""
    out = []
    m = n if endpoint else n - 1
    for i in range(n if not endpoint else n + 1):
        a = math.radians(a0 + (a1 - a0) * i / n)
        out.append((cx + r * math.cos(a), cy + r * math.sin(a)))
    return out


def rect(x0, y0, x1, y1, r=0.0):
    """A CCW rectangle whose corners are plate corners (3-tuples with radius r)."""
    return [(x0, y0, r), (x1, y0, r), (x1, y1, r), (x0, y1, r)]


def _is_ccw(pts):
    a = 0.0
    n = len(pts)
    for i in range(n):
        x0, y0 = pts[i][0], pts[i][1]
        x1, y1 = pts[(i + 1) % n][0], pts[(i + 1) % n][1]
        a += x0 * y1 - x1 * y0
    return a > 0


def _round(outline, n, radius_of):
    """Expands an outline: 2-tuples pass through, 3-tuple corners become n + 1 points on an arc of radius radius_of(r)
    (all on the corner itself when that radius is 0)."""
    out = []
    m = len(outline)
    for i in range(m):
        q = outline[i]
        if len(q) == 2:
            out.append((float(q[0]), float(q[1])))
            continue
        p = np.array(q[:2], np.float64)
        rr = radius_of(q[2])
        a = np.array(outline[i - 1][:2], np.float64)
        b = np.array(outline[(i + 1) % m][:2], np.float64)
        da, db = a - p, b - p
        la, lb = np.linalg.norm(da), np.linalg.norm(db)
        if rr <= 1e-6 or la < 1e-9 or lb < 1e-9:
            out += [tuple(p)] * (n + 1)
            continue
        da, db = da / la, db / lb
        ang = math.acos(float(np.clip(np.dot(da, db), -1.0, 1.0)))
        if ang > math.pi - 1e-3:
            out += [tuple(p)] * (n + 1)
            continue
        t = min(rr / math.tan(ang / 2), la * 0.45, lb * 0.45)
        r2 = t * math.tan(ang / 2)
        bis = da + db
        bis /= np.linalg.norm(bis)
        c = p + bis * (r2 / math.sin(ang / 2))
        p0, p1 = p + da * t, p + db * t
        a0 = math.atan2(p0[1] - c[1], p0[0] - c[0])
        a1 = math.atan2(p1[1] - c[1], p1[0] - c[0])
        d = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        for k in range(n + 1):
            aa = a0 + d * k / n
            out.append((c[0] + r2 * math.cos(aa), c[1] + r2 * math.sin(aa)))
    return out


def offset_loop(pts, d):
    """Insets a closed CCW polyline by d metres (inward for d > 0) with mitred corners. Repeated points move together."""
    P = np.asarray(pts, np.float64)
    n = len(P)
    out = np.empty_like(P)
    for i in range(n):
        j = i - 1
        k = 0
        while np.linalg.norm(P[j % n] - P[i]) < 1e-7 and k < n:
            j -= 1
            k += 1
        l = i + 1
        k = 0
        while np.linalg.norm(P[l % n] - P[i]) < 1e-7 and k < n:
            l += 1
            k += 1
        e0 = P[i] - P[j % n]
        e1 = P[l % n] - P[i]
        e0 /= max(np.linalg.norm(e0), 1e-12)
        e1 /= max(np.linalg.norm(e1), 1e-12)
        n0 = np.array([-e0[1], e0[0]])
        n1 = np.array([-e1[1], e1[0]])
        m = n0 + n1
        ml = np.linalg.norm(m)
        if ml < 1e-9:
            m = n0
        else:
            m /= ml
        c = max(float(np.dot(m, n1)), 0.35)
        out[i] = P[i] + m * (d / c)
    return [tuple(q) for q in out]


FRAMES = {  # name: (first axis, second axis, normal)
    "+X": ((0, 1, 0), (0, 0, 1), (1, 0, 0)), "-X": ((0, 1, 0), (0, 0, 1), (-1, 0, 0)),
    "+Y": ((1, 0, 0), (0, 0, 1), (0, 1, 0)), "-Y": ((1, 0, 0), (0, 0, 1), (0, -1, 0)),
    "+Z": ((1, 0, 0), (0, 1, 0), (0, 0, 1)), "-Z": ((1, 0, 0), (0, 1, 0), (0, 0, -1)),
}


def lining(base, inset=None, line=None, band=None, band_slot="m_paint_black", line_slot="m_lining"):
    """The company's lining for a panel of slot `base`: straw line, black band, straw line, set in from the edge."""
    i0 = S.LINING_INSET if inset is None else inset
    ln = S.LINING_LINE if line is None else line
    bd = S.LINING_BAND if band is None else band
    return [(i0, line_slot), (i0 + ln, band_slot), (i0 + ln + bd, line_slot), (i0 + ln + bd + ln, base)]


def line_only(base, inset=0.03, line=None, line_slot="m_lining"):
    ln = S.LINING_LINE if line is None else line
    return [(inset, line_slot), (inset + ln, base)]


def _grid_cut(ob, dirs, step):
    """Cuts a mesh along regular planes so no big flat face is left as a fan of slivers (they crack in ray tracing and
    simplify badly). dirs: unit vectors; planes every `step` metres along each."""
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    V = np.array([v.co[:] for v in bm.verts], np.float64)
    for d in dirs:
        d = np.asarray(d, np.float64)
        proj = V @ d
        lo, hi = float(proj.min()), float(proj.max())
        n = int(round((hi - lo) / step))
        for k in range(1, n):
            c = lo + (hi - lo) * k / n
            geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
            bmesh.ops.bisect_plane(bm, geom=geom, plane_co=tuple(d * c), plane_no=tuple(d), clear_outer=False, clear_inner=False, dist=1e-5)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()


def plate(outline, thick, slot, frame="+X", at=0.0, lines=None, chamfer=None, name="plate", part=None, cuts=None,
          corner_n=6, line_corner=None, back_slot=None, edge_slot=None, grid=0.26):
    """A closed slab from a 2D outline, its front face in the plane `at` (the world coordinate along the frame's axis),
    thickness going back from there.

      outline   CCW points in the plane's own two axes ((y, z) for X frames, (x, z) for Y frames, (x, y) for Z frames).
                A 2-tuple is a point on a curve; a 3-tuple (a, b, r) is a CORNER of the plate with radius r (0 = sharp).
      lines     [(inset from the edge, slot that starts there), ...]: lining cut into the front face as rings of faces
                that follow the outline; their corners are rounded even where the plate's are sharp. See lining().
      cuts      extra loops through the thickness at these depths (so bands across it can be painted with paint()).
      chamfer   the real bevel round the front edge (default standards.BEVEL).
    """
    ch = S.BEVEL if chamfer is None else chamfer
    ch = min(ch, thick * 0.45)
    if not _is_ccw(outline):
        outline = list(reversed(outline))
    E = _round(outline, corner_n, lambda r: r)
    n = len(E)
    loops = []       # (points2d, depth)
    slots = []       # slot of the ring between loop i and loop i + 1
    depths = [-thick] + sorted([-abs(c) for c in (cuts or []) if ch < abs(c) < thick]) + [-ch]
    for d in depths:
        loops.append((E, d))
    for _ in range(len(depths) - 1):
        slots.append(edge_slot or slot)
    F = offset_loop(E, ch) if ch > 0 else E
    loops.append((F, 0.0))
    slots.append(edge_slot or slot)
    cur = slot
    if lines:
        r_line = S.LINING_CORNER if line_corner is None else line_corner
        first = lines[0][0]
        G = _round(outline, corner_n, lambda r: max(r, r_line + first))
        for inset, s in lines:
            loops.append((offset_loop(G, inset), 0.0))
            slots.append(cur)
            cur = s
    verts, faces, fslots = [], [], []
    for pts, d in loops:
        verts += [(p[0], p[1], d) for p in pts]
    for k in range(len(loops) - 1):
        o, i = k * n, (k + 1) * n
        for j in range(n):
            j1 = (j + 1) % n
            faces.append((o + j, o + j1, i + j1, i + j))
            fslots.append(slots[k])
    last = (len(loops) - 1) * n
    faces.append(tuple(last + j for j in range(n)))
    fslots.append(cur)
    faces.append(tuple(reversed(range(n))))
    fslots.append(back_slot or edge_slot or slot)
    A, B, Nn = (np.array(v, np.float64) for v in FRAMES[frame])
    V = np.array(verts, np.float64)
    W = V[:, 0:1] * A + V[:, 1:2] * B + (V[:, 2:3]) * Nn + np.abs(Nn) * at
    if float(np.dot(np.cross(A, B), Nn)) < 0:
        faces = [tuple(reversed(f)) for f in faces]
    ob = mesh(name, W, faces, slot, part, True, fslots)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-5)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    ext = V[:, :2].max(0) - V[:, :2].min(0)
    if grid and float(ext.max()) > 0.8:
        _grid_cut(ob, [d for d, e in ((A, ext[0]), (B, ext[1])) if e > grid * 1.9], grid)
    sharp(ob, 30.0)
    # the flat faces are shaded flat: a big triangulated n-gon shaded smooth shows its triangle fan
    me = ob.data
    nrm = np.empty(len(me.polygons) * 3, np.float32)
    me.polygons.foreach_get("normal", nrm)
    flat = np.abs(nrm.reshape(-1, 3) @ Nn.astype(np.float32)) > 0.9999
    sm = np.ones(len(me.polygons), bool)
    sm[flat] = False
    me.polygons.foreach_set("use_smooth", sm)
    me.update()
    return ob


def holed_plate(a0, a1, b0, b1, holes, thick, slot, frame="+X", at=0.0, wall_slot=None, back_slot=None, name="panel", part=None, grid=0.30, cuts_a=(), front=None):
    """A rectangular slab with rectangular openings (window and door lights), built on a lattice so every face is a small
    rectangle. Plane coordinates as plate(). holes: [(a_lo, a_hi, b_lo, b_hi)]. The reveals get wall_slot."""
    def axis(lo, hi, cuts):
        pts = sorted(set([round(lo, 5), round(hi, 5)] + [round(c, 5) for c in cuts if lo < c < hi]))
        out = [pts[0]]
        for q in pts[1:]:
            n = max(1, int(math.ceil((q - out[-1]) / grid - 1e-6)))
            p0 = out[-1]
            out += [p0 + (q - p0) * k / n for k in range(1, n + 1)]
        return out
    As = axis(a0, a1, [h[0] for h in holes] + [h[1] for h in holes] + list(cuts_a))
    Bs = axis(b0, b1, [h[2] for h in holes] + [h[3] for h in holes])
    na, nb = len(As) - 1, len(Bs) - 1

    def solid(i, j):
        if i < 0 or j < 0 or i >= na or j >= nb:
            return False
        ca, cb = (As[i] + As[i + 1]) / 2, (Bs[j] + Bs[j + 1]) / 2
        return not any(h[0] < ca < h[1] and h[2] < cb < h[3] for h in holes)

    index, verts, faces, fslots = {}, [], [], []

    def v(i, j, k):
        key = (i, j, k)
        if key not in index:
            index[key] = len(verts)
            verts.append((As[i], Bs[j], -thick * k))
        return index[key]

    ws = wall_slot or slot
    for i in range(na):
        for j in range(nb):
            if not solid(i, j):
                continue
            faces.append((v(i, j, 0), v(i + 1, j, 0), v(i + 1, j + 1, 0), v(i, j + 1, 0)))
            fslots.append((front((As[i] + As[i + 1]) / 2, (Bs[j] + Bs[j + 1]) / 2) if front else None) or slot)
            faces.append((v(i, j, 1), v(i, j + 1, 1), v(i + 1, j + 1, 1), v(i + 1, j, 1)))
            fslots.append(back_slot or slot)
            if not solid(i + 1, j):
                faces.append((v(i + 1, j, 0), v(i + 1, j, 1), v(i + 1, j + 1, 1), v(i + 1, j + 1, 0)))
                fslots.append(ws)
            if not solid(i - 1, j):
                faces.append((v(i, j, 0), v(i, j + 1, 0), v(i, j + 1, 1), v(i, j, 1)))
                fslots.append(ws)
            if not solid(i, j + 1):
                faces.append((v(i, j + 1, 0), v(i + 1, j + 1, 0), v(i + 1, j + 1, 1), v(i, j + 1, 1)))
                fslots.append(ws)
            if not solid(i, j - 1):
                faces.append((v(i, j, 0), v(i, j, 1), v(i + 1, j, 1), v(i + 1, j, 0)))
                fslots.append(ws)
    A, B, Nn = (np.array(q, np.float64) for q in FRAMES[frame])
    V = np.array(verts, np.float64)
    W = V[:, 0:1] * A + V[:, 1:2] * B + V[:, 2:3] * Nn + np.abs(Nn) * at
    if float(np.dot(np.cross(A, B), Nn)) < 0:
        faces = [tuple(reversed(f)) for f in faces]
    ob = mesh(name, W, faces, slot, part, False, fslots)
    ob.data.shade_flat()
    return ob


def box(x0, x1, y0, y1, z0, z1, slot, chamfer=None, name="box", part=None, lines=None, frame="+Z"):
    """An axis-aligned chamfered block. `frame` picks which face is the plate's front (and takes the lining)."""
    lo = (min(x0, x1), min(y0, y1), min(z0, z1))
    hi = (max(x0, x1), max(y0, y1), max(z0, z1))
    ax = "XYZ".index(frame[1])
    o = [i for i in range(3) if i != ax]
    outline = rect(lo[o[0]], lo[o[1]], hi[o[0]], hi[o[1]])
    at = hi[ax] if frame[0] == "+" else lo[ax]
    return plate(outline, hi[ax] - lo[ax], slot, frame, at, lines, chamfer, name, part)


# ---------------------------------------------------------------- revolve and tubes

AXES = {"Z": ((1, 0, 0), (0, 1, 0), (0, 0, 1)), "Y": ((0, 0, 1), (1, 0, 0), (0, 1, 0)), "X": ((0, 1, 0), (0, 0, 1), (1, 0, 0))}


def revolve(profile, axis="Z", at=(0, 0, 0), seg=32, slot="nosnow_black", name="rev", part=None, angle=32.0, subdiv=0):
    """A surface of revolution about a line through `at` along `axis`. profile: [(r, t)] with t along the axis, running
    counter-clockwise round the section when r is drawn to the right and t up (out along the bottom, up the outside, back
    in along the top). End it on the axis (r = 0) or where it started to close the solid."""
    material(slot)
    ob = shapes.lathe(profile, seg, name=name, mat=slot, part=part or name, close_bottom=False, close_top=False, subdiv=subdiv)
    u, v, w = AXES[axis]
    M = Matrix((u, v, w)).transposed().to_4x4()
    M.translation = Vector(at)
    ob.data.transform(M)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-5)
    bmesh.ops.dissolve_degenerate(bm, edges=bm.edges, dist=2e-5)
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.update()
    sharp(ob, angle)
    return ob


def disc_profile(r, t0, t1, ch=0.004):
    """A plain chamfered cylinder from t0 to t1 as a revolve profile."""
    c = min(ch, r * 0.4, abs(t1 - t0) * 0.4)
    return [(0, t0), (r - c, t0), (r, t0 + c), (r, t1 - c), (r - c, t1), (0, t1)]


def fillet_path(points, radius, n=5):
    """Replaces every interior corner of a 3D polyline with an arc of `radius` (shortened where the legs are short)."""
    P = [np.asarray(p, np.float64) for p in points]
    if len(P) < 3 or radius <= 0:
        return [tuple(p) for p in P]
    out = [tuple(P[0])]
    for i in range(1, len(P) - 1):
        p, a, b = P[i], P[i - 1], P[i + 1]
        da, db = a - p, b - p
        la, lb = np.linalg.norm(da), np.linalg.norm(db)
        da, db = da / la, db / lb
        ang = math.acos(float(np.clip(np.dot(da, db), -1.0, 1.0)))
        if ang > math.pi - 0.02:
            out.append(tuple(p))
            continue
        t = min(radius / math.tan(ang / 2), la * 0.48, lb * 0.48)
        for k in range(n + 1):
            f = k / n
            # quadratic Bezier through the corner: close enough to an arc for a pipe
            q = (1 - f) ** 2 * (p + da * t) + 2 * f * (1 - f) * p + f ** 2 * (p + db * t)
            out.append(tuple(q))
    out.append(tuple(P[-1]))
    return out


def tube(path, r, slot="nosnow_steel", n=10, fillet=0.0, name="tube", part=None, closed=False):
    """A round bar along a 3D path (handrails, pipes, brake rods). fillet rounds the corners."""
    material(slot)
    pts = fillet_path(path, fillet) if fillet > 0 else [tuple(p) for p in path]
    ob = shapes.sweep(shapes.circle_section(r, n), pts, name=name, mat=slot, part=part or name, closed_path=closed)
    sharp(ob, 50.0)
    return ob


def bar(path, w, h, slot="nosnow_steel", chamfer=0.004, name="bar", part=None, up=None, fillet=0.0):
    """A flat bar (w across, h along the `up` direction) along a path."""
    material(slot)
    pts = fillet_path(path, fillet) if fillet > 0 else [tuple(p) for p in path]
    ob = shapes.sweep(shapes.rect_section(w, h, chamfer), pts, name=name, mat=slot, part=part or name, up=up)
    sharp(ob, 30.0)
    return ob


# ---------------------------------------------------------------- many small things in one mesh

def scatter(unit_verts, unit_faces, mats, slot, name="scatter", part=None):
    """Copies of one small mesh under a list of 4x4 matrices, as one object."""
    uvs = np.asarray(unit_verts, np.float64)
    nv = len(uvs)
    V, F = [], []
    h = np.concatenate([uvs, np.ones((nv, 1))], 1)
    for k, M in enumerate(mats):
        M = np.asarray(M, np.float64)
        V.append((h @ M.T)[:, :3])
        F += [tuple(i + k * nv for i in f) for f in unit_faces]
    ob = mesh(name, np.concatenate(V, 0), F, slot, part, True)
    return ob


def _dome_unit(r, h, n=6):
    """A closed low dome (a rivet head): base ring, one mid ring, a pole."""
    verts, faces = [], []
    for k, (rr, zz) in enumerate(((r, 0.0), (r * 0.72, h * 0.68))):
        for i in range(n):
            a = 2 * math.pi * i / n
            verts.append((rr * math.cos(a), rr * math.sin(a), zz))
    verts.append((0, 0, h))
    for i in range(n):
        j = (i + 1) % n
        faces.append((i, j, n + j, n + i))
        faces.append((n + i, n + j, 2 * n))
    faces.append(tuple(reversed(range(n))))
    return verts, faces


def _frame_from_normal(p, nrm):
    z = Vector(nrm).normalized()
    x = z.orthogonal().normalized()
    y = z.cross(x)
    M = Matrix((x, y, z)).transposed().to_4x4()
    M.translation = Vector(p)
    return M


def studs(points, normals, r=0.012, h=None, slot="nosnow_black", name="studs", part=None, sink=0.002, n=6):
    """Rivet or bolt heads at points, standing along normals (one normal for all, or one each)."""
    verts, faces = _dome_unit(r, h if h is not None else r * 0.75, n)
    verts = [(x, y, z - sink) for x, y, z in verts]
    if len(normals) == 3 and not hasattr(normals[0], "__len__"):
        normals = [normals] * len(points)
    mats = [_frame_from_normal(p, q) for p, q in zip(points, normals)]
    ob = scatter(verts, faces, mats, slot, name, part)
    sharp(ob, 50.0)
    return ob


def hexnut(points, normals, r=0.02, h=0.016, slot="nosnow_black", name="nuts", part=None):
    """Hexagonal nuts on a short stud."""
    verts, faces = [], []
    for zz, rr in ((-0.003, r), (h * 0.8, r), (h, r * 0.82)):
        for i in range(6):
            a = math.pi / 3 * i
            verts.append((rr * math.cos(a), rr * math.sin(a), zz))
    verts.append((0, 0, h * 1.25))
    for k in range(2):
        for i in range(6):
            j = (i + 1) % 6
            faces.append((k * 6 + i, k * 6 + j, k * 6 + 6 + j, k * 6 + 6 + i))
    for i in range(6):
        faces.append((12 + i, 12 + (i + 1) % 6, 18))
    faces.append(tuple(reversed(range(6))))
    if len(normals) == 3 and not hasattr(normals[0], "__len__"):
        normals = [normals] * len(points)
    ob = scatter(verts, faces, [_frame_from_normal(p, q) for p, q in zip(points, normals)], slot, name, part)
    ob.data.shade_flat()
    return ob


# ---------------------------------------------------------------- wheels

def wheel(dia, spokes, centre_slot="nosnow_black", crank=None, pin_end=None, balance=False, name="wheel", boss_r=None,
          spoke_phase=0.5, pin_collar=None):
    """One spoked wheel on the +X side, around an axle along X through the origin. Returns a list of objects.

      crank    (radius, angle_deg): a crank boss and pin; the angle is measured from straight down towards +Y (the way the
               pin moves when the vehicle runs forward, towards -Y).
      pin_end  x of the outer end of the crank pin (it carries the rods)
      balance  a crescent balance weight opposite the crank
    """
    R = dia / 2.0
    x0, x1 = S.WHEEL_BACK_X, S.WHEEL_BACK_X + S.TYRE_WIDTH
    k = (dia / 1.9) ** 0.5
    tyre_in = R - 0.062 * max(k, 0.8)
    rim_in = tyre_in - 0.055 * max(k, 0.8)
    br = boss_r if boss_r is not None else 0.085 + 0.05 * dia
    objs = []
    fd = S.FLANGE_DEPTH
    tyre = revolve([(tyre_in, x0), (R + fd - 0.006, x0), (R + fd, x0 + 0.008), (R + fd - 0.004, x0 + 0.020), (R + 0.006, x0 + 0.032),
                    (R + 0.0015, x0 + 0.044), (R - 0.004, x1 - 0.012), (R - 0.014, x1), (tyre_in, x1), (tyre_in, x0)],
                   "X", seg=max(48, int(dia * 44)), slot="nosnow_steel", name=name + "_tyre")
    objs.append(tyre)
    rim = revolve([(rim_in, x0 + 0.012), (tyre_in + 0.004, x0 + 0.012), (tyre_in + 0.004, x1 - 0.010), (tyre_in - 0.008, x1 - 0.006),
                   (rim_in + 0.006, x1 - 0.006), (rim_in, x1 - 0.014), (rim_in, x0 + 0.012)],
                  "X", seg=max(48, int(dia * 44)), slot=centre_slot, name=name + "_rim")
    objs.append(rim)
    xb = x1 + 0.040 * k
    boss = revolve([(0, x0 - 0.02), (br, x0 - 0.02), (br, x0 + 0.04), (br * 1.02, x1 - 0.03), (br * 0.96, x1 + 0.012 * k), (br * 0.80, xb - 0.006),
                    (br * 0.74, xb), (0, xb)], "X", seg=28, slot=centre_slot, name=name + "_boss")
    objs.append(boss)
    cap = revolve([(0, xb - 0.004), (br * 0.46, xb - 0.004), (br * 0.46, xb + 0.010), (br * 0.40, xb + 0.016), (0, xb + 0.016)], "X", seg=18,
                  slot="nosnow_steel", name=name + "_axle_end")
    objs.append(cap)
    # spokes: an oval section that swells into the boss and the rim like a casting
    xc = (x0 + x1) / 2 + 0.004
    at, ax = 0.036 * k, 0.024 * k           # half sizes at mid spoke: across the wheel plane, along the axle
    r_a, r_b = br * 0.9, rim_in + 0.012
    stations = [(r_a, 1.9, 1.25), (r_a + 0.045 * k, 1.25, 1.12), (r_a + 0.12 * k, 1.04, 1.04), ((r_a + r_b) / 2, 0.92, 0.96),
                (r_b - 0.09 * k, 0.86, 0.9), (r_b - 0.03 * k, 1.12, 0.98), (r_b, 1.65, 1.1)]
    m = 10
    uv_, uf = [], []
    for si, (rr, st, sx) in enumerate(stations):
        for j in range(m):
            a = 2 * math.pi * j / m
            uv_.append((xc + ax * sx * math.sin(a), at * st * math.cos(a), -rr))  # the unit spoke points straight down
    for si in range(len(stations) - 1):
        for j in range(m):
            j1 = (j + 1) % m
            uf.append((si * m + j, si * m + j1, (si + 1) * m + j1, (si + 1) * m + j))
    uf.append(tuple(range(m)))
    uf.append(tuple(reversed(range((len(stations) - 1) * m, len(stations) * m))))
    mats = [Matrix.Rotation(2 * math.pi * (i + spoke_phase) / spokes, 4, "X") for i in range(spokes)]
    sp = scatter(uv_, uf, mats, centre_slot, name + "_spokes")
    recalc(sp)
    sharp(sp, 45.0)
    objs.append(sp)
    if crank:
        cr, ca = crank
        a = math.radians(ca)
        py, pz = cr * math.sin(a), -cr * math.cos(a)
        pr = 0.105 * k if dia > 1.5 else 0.085
        # the crank web: the hull of the boss circle and the pin boss circle
        base = math.degrees(math.atan2(pz, py))
        d = cr
        hub_r = br * 0.98
        al = math.degrees(math.acos((hub_r - pr) / d))
        out = arc(0, 0, hub_r, base + al, base + 360 - al, 20) + arc(py, pz, pr, base - al, base + al, 12)
        web = plate(out, (x1 + 0.026 * k) - (x0 + 0.03), centre_slot, "+X", x1 + 0.026 * k, name=name + "_crank", chamfer=0.008)
        objs.append(web)
        pe = pin_end if pin_end is not None else x1 + 0.12
        pin = revolve([(0, x1), (0.048, x1), (0.048, pe - 0.022), (0.066, pe - 0.022), (0.066, pe - 0.006), (0.060, pe), (0.030, pe), (0.030, pe + 0.012), (0, pe + 0.012)],
                      "X", at=(0, py, pz), seg=18, slot="nosnow_steel", name=name + "_pin")
        objs.append(pin)
        if pin_collar:   # the spacer between the coupling rod and the connecting rod on the driving pin
            ca_, cb_ = pin_collar
            objs.append(revolve([(0.04, ca_), (0.064, ca_), (0.07, ca_ + 0.006), (0.07, cb_ - 0.006), (0.064, cb_), (0.04, cb_), (0.04, ca_)], "X", at=(0, py, pz), seg=18, slot="nosnow_steel",
                                name=name + "_collar"))
        if balance:
            ba = base + 180.0
            span = 36.0 if dia > 1.5 else 44.0
            ro = rim_in + 0.004
            out = arc(0, 0, ro, ba - span, ba + span, 18)
            p0, p1 = out[0], out[-1]
            inner = arc(0, 0, ro * math.cos(math.radians(span)) * 1.04, ba + span * 0.55, ba - span * 0.55, 8)
            bw = plate([(p0[0], p0[1], 0.0)] + out[1:-1] + [(p1[0], p1[1], 0.0)] + inner, (x1 - 0.022) - (x0 + 0.02), centre_slot, "+X", x1 - 0.022,
                       name=name + "_balance", chamfer=0.006)
            objs.append(bw)
    return objs


def wheelset(dia, spokes, name, centre_slot="nosnow_black", crank_r=None, pin_end=None, balance=False, lead_deg=90.0, boss_r=None, pin_collar=None):
    """Two wheels and their axle as ONE mesh whose origin is the axle centre (a contract "wheelset" part).
    With crank_r: the -X wheel's pin is straight down in the rest pose and the +X wheel's pin is lead_deg ahead of it."""
    objs = []
    right = wheel(dia, spokes, centre_slot, (crank_r, lead_deg) if crank_r else None, pin_end, balance, name + "_r", boss_r, pin_collar=pin_collar)
    left_src = wheel(dia, spokes, centre_slot, (crank_r, 0.0) if crank_r else None, pin_end, balance, name + "_l", boss_r, spoke_phase=0.0 if not crank_r else 0.5, pin_collar=pin_collar)
    left = []
    for o in left_src:
        o.data.transform(Matrix.Scale(-1.0, 4, (1, 0, 0)))
        o.data.flip_normals()
        left.append(o)
    axle = revolve(disc_profile(S.AXLE_RADIUS, -S.WHEEL_BACK_X - 0.01, S.WHEEL_BACK_X + 0.01), "X", seg=16, slot="nosnow_black", name=name + "_axle")
    objs = right + left + [axle]
    ob = join(objs, name)
    return ob


# ---------------------------------------------------------------- rods

def _i_section(t, h, flute=0.009, flange=0.2):
    hf = h * flange
    return [(-t / 2, -h / 2), (t / 2, -h / 2), (t / 2, -h / 2 + hf), (t / 2 - flute, -h / 2 + hf + 0.004), (t / 2 - flute, h / 2 - hf - 0.004),
            (t / 2, h / 2 - hf), (t / 2, h / 2), (-t / 2, h / 2), (-t / 2, h / 2 - hf), (-t / 2 + flute, h / 2 - hf - 0.004),
            (-t / 2 + flute, -h / 2 + hf + 0.004), (-t / 2, -h / 2 + hf)]


def side_rod(length, x, name, r0=0.095, r1=0.095, thick=0.052, h0=0.10, h1=0.10, belly=0.22, strap=False, oil=True, first_eye=True):
    """A fluted steel rod along +Y from a pin eye at the origin (y = 0, z = 0) to one at y = length, centred on the plane
    x. Coupling rod: equal eyes and a fish-belly. Connecting rod: r0 small end, r1 big end (strap=True makes the big end a
    strapped block). Returns ONE object with its origin at the first eye, ready to be a moving part."""
    objs = []
    t = thick
    path = [(x, r0 * 0.7, 0), (x, length * 0.5, 0), (x, length - r1 * 0.7, 0)]

    def sc(f):
        h = h0 + (h1 - h0) * f
        return (1.0, (h / h0) * (1.0 + belly * math.sin(math.pi * f)))

    material("nosnow_steel")
    b = shapes.sweep(_i_section(t * 0.78, h0), [(x, r0 * 0.7 + (length - (r0 + r1) * 0.7) * i / 12.0, 0) for i in range(13)], scale=sc,
                     name=name + "_bar", mat="nosnow_steel", part=name)
    sharp(b, 30.0)
    objs.append(b)
    for yy, rr, big in ((0.0, r0, False), (length, r1, strap)):
        if yy == 0.0 and not first_eye:
            continue
        if big:
            blk = box(x - t / 2 - 0.004, x + t / 2 + 0.004, yy - rr * 0.95, yy + rr * 1.05, -rr * 1.12, rr * 1.12, "nosnow_steel", chamfer=0.01, name=name + "_strap", frame="+X")
            objs.append(blk)
            objs.append(hexnut([(x + t / 2 + 0.004, yy + rr * 0.8, rr * 0.72), (x + t / 2 + 0.004, yy + rr * 0.8, -rr * 0.72)], (1, 0, 0), 0.016, 0.012, "nosnow_steel", name + "_cotters"))
        else:
            eye = revolve([(0, -t / 2), (rr - 0.006, -t / 2), (rr, -t / 2 + 0.006), (rr, t / 2 - 0.006), (rr - 0.006, t / 2), (0, t / 2)], "X", at=(x, yy, 0),
                          seg=28, slot="nosnow_steel", name=name + "_eye")
            objs.append(eye)
        brass = revolve([(0, t / 2 - 0.002), (rr * 0.66, t / 2 - 0.002), (rr * 0.66, t / 2 + 0.005), (rr * 0.60, t / 2 + 0.008), (0, t / 2 + 0.008)], "X", at=(x, yy, 0), seg=24,
                        slot="m_brass", name=name + "_bush")
        objs.append(brass)
        if oil:
            cup = revolve([(0, rr * 0.9), (0.017, rr * 0.9), (0.017, rr + 0.03), (0.021, rr + 0.034), (0.021, rr + 0.048), (0.012, rr + 0.054), (0, rr + 0.054)], "Z", at=(x, yy, 0), seg=10,
                          slot="m_brass", name=name + "_oilcup")
            objs.append(cup)
    ob = join(objs, name)
    return ob


# ---------------------------------------------------------------- standard fittings

def buffer(y_face, toward=-1, x=None, z=None, name="buffer", stock_slot="nosnow_black", length=None):
    """One round buffer on the +X side: the head's face at y_face, the stock running back (opposite to `toward`) to the buffer
    beam. toward = -1 for the front end of a vehicle, +1 for the rear. Returns [stock, ram+head]."""
    x = S.BUFFER_X if x is None else x
    z = S.BUFFER_Z if z is None else z
    L = S.BUFFER_LENGTH if length is None else length
    d = -toward   # direction from the head back to the beam, along Y

    def prof(pts):
        # profile t runs from the head face (0) to the beam (L); revolve() wants t increasing, so build along +Y then flip
        return pts

    head = revolve([(0, 0.0), (S.BUFFER_HEAD_R * 0.55, 0.004), (S.BUFFER_HEAD_R * 0.9, 0.012), (S.BUFFER_HEAD_R, 0.024), (S.BUFFER_HEAD_R, S.BUFFER_HEAD_THICK - 0.008),
                    (S.BUFFER_HEAD_R - 0.012, S.BUFFER_HEAD_THICK), (0.062, S.BUFFER_HEAD_THICK + 0.02), (0.058, L * 0.52), (0, L * 0.52)], "Y", at=(0, 0, 0), seg=32,
                   slot="nosnow_steel", name=name + "_head")
    stock = revolve([(0, L * 0.40), (0.082, L * 0.40), (0.086, L * 0.43), (0.098, L * 0.47), (0.094, L * 0.50), (0.10, L - 0.07), (0.112, L - 0.05), (0.150, L - 0.035), (0.150, L - 0.004), (0, L - 0.004)],
                    "Y", at=(0, 0, 0), seg=24, slot=stock_slot, name=name + "_stock")
    base = box(-0.16, 0.16, L - 0.03, L + 0.004, -0.16, 0.16, stock_slot, chamfer=0.006, name=name + "_base", frame="-Y")
    nuts = hexnut([(sx * 0.125, L - 0.03, sz * 0.125) for sx in (-1, 1) for sz in (-1, 1)], (0, -1, 0), 0.017, 0.014, stock_slot, name + "_nuts")
    out = []
    for o in (head, stock, base, nuts):
        if d < 0:   # the stock runs towards -Y from the head: mirror along Y
            o.data.transform(Matrix.Scale(-1.0, 4, (0, 1, 0)))
            o.data.flip_normals()
        move(o, x, y_face, z)
        o["part"] = name
        out.append(o)
    return out


def draw_hook(y_plane, toward=-1, z=None, name="hook"):
    """The draw hook on the centre line: its throat S.HOOK_REACH behind the coupling plane y_plane. toward as buffer()."""
    z = S.COUPLER_Z if z is None else z
    t = toward
    yb = y_plane - t * (S.BUFFER_CLEAR + S.BUFFER_LENGTH)   # the beam face
    y0 = y_plane - t * S.HOOK_REACH
    # the shank leaves the beam, dips into the throat and rises to the point at the front: the link drops in from above
    pts = [(0, yb - t * 0.03, z), (0, y0 - t * 0.13, z), (0, y0 - t * 0.06, z - 0.02), (0, y0, z - 0.07), (0, y0 + t * 0.06, z - 0.045),
           (0, y0 + t * 0.085, z + 0.05)]
    material("nosnow_steel")
    hook = shapes.sweep(shapes.rect_section(0.05, 0.06, 0.008), pts, name=name, mat="nosnow_steel", part=name, path_subdiv=3,
                        scale=lambda f: 1.0 - 0.45 * max(0.0, f - 0.7) / 0.3, up=(1, 0, 0))
    sharp(hook, 40.0)
    plate_ = box(-0.11, 0.11, yb - 0.012, yb + 0.012, z - 0.12, z + 0.10, "nosnow_black", chamfer=0.005, name=name + "_plate", part=name, frame="-Y" if t < 0 else "+Y")
    return [hook, plate_]


def leaf_spring(y, z_top, length=0.9, leaves=7, x=0.0, width=0.09, name="spring", slot="nosnow_black", camber=0.06, thick=0.014):
    """A leaf spring hanging in the YZ plane: the longest leaf on top at z_top (at its ends), the pack curving down to the buckle."""
    objs = []
    for i in range(leaves):
        ln = length * (1.0 - 0.11 * i)
        pts = []
        for k in range(9):
            f = k / 8.0 * 2 - 1
            pts.append((x, y + f * ln / 2, z_top - camber * (1 - f * f) * (length / ln) ** 0 - i * thick - camber * 0.0))
        # every leaf follows the same curve, shifted down by its thickness
        pts = [(p[0], p[1], z_top - camber * (1 - ((p[1] - y) / (length / 2)) ** 2) - i * thick) for p in pts]
        objs.append(bar(pts, thick * 0.92, width, slot, 0.002, f"{name}_{i}", name, up=(1, 0, 0)))
    zb = z_top - camber - leaves * thick
    objs.append(box(x - width / 2 - 0.012, x + width / 2 + 0.012, y - 0.05, y + 0.05, zb - 0.012, z_top - camber + 0.012, slot, chamfer=0.006, name=name + "_buckle", part=name, frame="+X"))
    return objs


def axlebox(y, z_axle, x_face, name="axlebox", slot="nosnow_black", w=0.26, h=0.30, depth=0.16, spring=True, spring_len=0.95, guard=True, hang_to=None):
    """An outside axlebox on the +X side with its W-iron (axle guard) and leaf spring above: wagons, coaches, tenders.
    x_face is the outer face of the box. Returns a list of objects (mirror them for the other side)."""
    objs = []
    x1 = x_face
    x0 = x1 - depth
    out = [(y - w / 2, z_axle - h * 0.45, 0.03), (y + w / 2, z_axle - h * 0.45, 0.03), (y + w / 2, z_axle + h * 0.42, 0.0), (y + w * 0.36, z_axle + h * 0.55, 0.0),
           (y - w * 0.36, z_axle + h * 0.55, 0.0), (y - w / 2, z_axle + h * 0.42, 0.0)]
    objs.append(plate(out, depth, slot, "+X", x1, name=name + "_box", part=name, chamfer=0.012))
    lid = plate(rect(y - w * 0.36, z_axle - h * 0.30, y + w * 0.36, z_axle + h * 0.22, 0.03), 0.02, slot, "+X", x1 + 0.014, name=name + "_lid", part=name, chamfer=0.006)
    objs.append(lid)
    objs.append(hexnut([(x1 + 0.014, y - w * 0.27, z_axle + h * 0.13), (x1 + 0.014, y + w * 0.27, z_axle + h * 0.13)], (1, 0, 0), 0.013, 0.01, slot, name + "_nuts", name))
    if guard:
        zt = z_axle + h * 0.55 + (0.36 if spring else 0.12)
        gx = x0 + 0.045
        wi = [(y - w * 0.5 - 0.035, z_axle - h * 0.62, 0.0), (y - w * 0.5 + 0.02, z_axle - h * 0.62, 0.0), (y - w * 0.5 + 0.02, z_axle + h * 0.2, 0.0),
              (y - w * 0.5 + 0.02 - 0.0, zt - 0.10, 0.0), (y + w * 0.5 - 0.02, zt - 0.10, 0.0), (y + w * 0.5 - 0.02, z_axle - h * 0.62, 0.0), (y + w * 0.5 + 0.035, z_axle - h * 0.62, 0.0),
              (y + w * 0.5 + 0.035, z_axle + h * 0.3, 0.0), (y + w * 0.5 + 0.30, zt, 0.0), (y - w * 0.5 - 0.30, zt, 0.0), (y - w * 0.5 - 0.035, z_axle + h * 0.3, 0.0)]
        objs.append(plate(wi, 0.022, slot, "+X", gx, name=name + "_guard", part=name, chamfer=0.004))
        objs.append(bar([(gx - 0.011, y - w * 0.5 - 0.05, z_axle - h * 0.66), (gx - 0.011, y + w * 0.5 + 0.05, z_axle - h * 0.66)], 0.03, 0.022, slot, 0.003, name + "_tie", name, up=(1, 0, 0)))
    if spring:
        zs = z_axle + h * 0.55 + 0.06 + 6 * 0.014 - 0.004     # the buckle sits on the box
        objs += leaf_spring(y, zs, spring_len, 6, (x0 + x1) / 2 + 0.01, 0.085, name + "_spring", slot)
        for sy in (-1, 1):   # hangers: bolted to the frame behind, reaching up to `hang_to`
            objs.append(box(x0 - 0.006, (x0 + x1) / 2 + 0.055, y + sy * spring_len / 2 - 0.035, y + sy * spring_len / 2 + 0.035, zs - 0.035, max(zs + 0.10, hang_to or 0.0), slot, chamfer=0.006,
                            name=name + "_hanger", part=name, frame="+X"))
    return objs


def steps(y0, y1, x_plate, z_top, treads=(0.43, 0.88), slot="nosnow_black", name="steps", out=0.11, inn=0.18):
    """Footsteps on the +X side: a backing plate hanging from z_top with treads through it. Mirror for the other side."""
    zs = sorted(treads) + [z_top]
    objs = []
    for k, (za, zb) in enumerate(zip(zs, zs[1:])):   # the backing plate in lapped lengths that end inside a tread
        objs.append(plate([(y0, za + 0.008, 0.0), (y1, za + 0.008, 0.0), (y1, zb + (0.018 if zb != z_top else 0.0), 0.0), (y0, zb + (0.018 if zb != z_top else 0.0), 0.0)], 0.014, slot, "+X",
                          x_plate - 0.0015 * k, name=name + "_plate", part=name, chamfer=0.003, grid=0.0))
    for z in treads:
        objs.append(box(x_plate - inn, x_plate + out, y0 - 0.02, y1 + 0.02, z, z + 0.028, slot, 0.006, name + "_tread", name))
    return objs


def coal_heap(x0, x1, y0, y1, z_base, height, seed=1, name="coal", lump=0.11, slot="m_coal", nx=None, ny=None, tilt=0.0, lumps=16):
    """A heaped load of coal: a mounded surface of angular lumps, closed underneath. Deterministic per seed."""
    rs = np.random.RandomState(seed)
    nx = nx or max(6, int((x1 - x0) / lump))
    ny = ny or max(6, int((y1 - y0) / lump))
    xs = np.linspace(x0, x1, nx + 1)
    ys = np.linspace(y0, y1, ny + 1)
    X, Y = np.meshgrid(xs, ys, indexing="ij")
    u = (X - x0) / (x1 - x0) * 2 - 1
    v = (Y - y0) / (y1 - y0) * 2 - 1
    mound = np.clip(1 - 0.75 * u ** 2, 0, 1) * np.clip(1 - 0.55 * np.abs(v) ** 2.2, 0, 1)
    low = rs.uniform(-1, 1, (4, 6))
    lowf = np.zeros_like(X)
    for i in range(4):
        lowf += low[i, 0] * np.sin(u * (1.5 + i) + low[i, 1] * 3) * np.cos(v * (2.0 + i * 1.3) + low[i, 2] * 3) * 0.12
    big = rs.uniform(-1, 1, (nx // 2 + 2, ny // 2 + 2))   # a coarser layer: some lumps are twice the size
    bigf = big[(np.arange(nx + 1) // 2)[:, None], (np.arange(ny + 1) // 2)[None, :]]
    Z = z_base + height * (0.35 + 0.65 * mound) * (1 + lowf) * (1 + tilt * v) + rs.uniform(-1, 1, X.shape) * lump * 0.36 + bigf * lump * 0.34
    X = X + rs.uniform(-1, 1, X.shape) * lump * 0.3
    Y = Y + rs.uniform(-1, 1, Y.shape) * lump * 0.3
    X[0, :], X[-1, :], Y[:, 0], Y[:, -1] = x0, x1, y0, y1
    Z[0, :] = Z[-1, :] = z_base
    Z[:, 0] = Z[:, -1] = z_base
    verts = [(X[i, j], Y[i, j], Z[i, j]) for i in range(nx + 1) for j in range(ny + 1)]
    idx = lambda i, j: i * (ny + 1) + j  # noqa: E731
    faces = []
    for i in range(nx):
        for j in range(ny):
            a, b, c, d = idx(i, j), idx(i + 1, j), idx(i + 1, j + 1), idx(i, j + 1)
            if rs.rand() < 0.5:
                faces += [(a, b, c), (a, c, d)]
            else:
                faces += [(a, b, d), (b, c, d)]
    k = len(verts)
    verts += [(x0, y0, z_base - 0.05), (x1, y0, z_base - 0.05), (x1, y1, z_base - 0.05), (x0, y1, z_base - 0.05)]
    faces.append((k + 3, k + 2, k + 1, k))
    for (i0, j0, i1, j1, ka, kb) in ((0, 0, nx, 0, k, k + 1), (nx, 0, nx, ny, k + 1, k + 2), (nx, ny, 0, ny, k + 2, k + 3), (0, ny, 0, 0, k + 3, k)):
        steps = max(abs(i1 - i0), abs(j1 - j0))
        ring = [idx(i0 + (i1 - i0) * s // steps, j0 + (j1 - j0) * s // steps) for s in range(steps + 1)]
        faces.append(tuple([ka] + ring + [kb])[::-1])
    ob = mesh(name, verts, faces, slot, name, False)
    recalc(ob)
    ob.data.shade_flat()
    if not lumps:
        return ob
    # loose lumps lying on the heap: a height field alone reads as a quilt; real coal has pieces with undersides
    units = []
    for k in range(6):
        bm = bmesh.new()
        for _ in range(11):
            d = rs.normal(size=3)
            d /= max(np.linalg.norm(d), 1e-9)
            bm.verts.new(tuple(d * rs.uniform(0.75, 1.0) * np.array([1.0, rs.uniform(0.65, 1.0), rs.uniform(0.5, 0.8)])))
        res = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=list(set(res["geom_unused"] + res["geom_interior"])), context="VERTS")
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.verts.index_update()
        units.append(([tuple(v.co) for v in bm.verts], [tuple(v.index for v in f.verts) for f in bm.faces]))
        bm.free()
    n_l = int((x1 - x0) * (y1 - y0) * lumps)
    V, F = [], []
    for k in range(n_l):
        i, j = rs.randint(1, nx), rs.randint(1, ny)
        sc = lump * rs.uniform(0.55, 1.15)
        M = (Matrix.Translation((float(X[i, j]), float(Y[i, j]), float(Z[i, j]) + sc * 0.18)) @ Matrix.Rotation(rs.uniform(0, 6.283), 4, Vector(rs.normal(size=3)).normalized())
             @ Matrix.Scale(sc, 4))
        uvs, ufs = units[k % len(units)]
        base = len(V)
        V += [tuple(M @ Vector(q)) for q in uvs]
        F += [tuple(base + q for q in f) for f in ufs]
    lo = mesh(name + "_lumps", V, F, slot, name, False)
    lo.data.shade_flat()
    return join([ob, lo], name)


# ---------------------------------------------------------------- finishing

def finish(objs, name, part=None):
    """Joins a vehicle's (or a moving part's) objects into the one mesh that is exported: metre UVs, unused slots dropped."""
    ob = join(objs, name, part)
    prune_slots(ob)
    shapes.triangulate(ob)
    # slivers of no area render as black hairlines: count them
    me = ob.data
    me.calc_loop_triangles()
    n = len(me.loop_triangles)
    ar = np.empty(n, np.float32)
    me.loop_triangles.foreach_get("area", ar)
    bad = int((ar < 1e-10).sum())
    if bad:
        print(f"finish: {name}: {bad} zero-area triangles of {n}")
    uv.box_metres(ob)
    return ob


def place_copy(ob, at, name=None, yaw=0.0):
    """A copy of a finished part moved to `at` (for the assembled review scene: the export stays at its pivot)."""
    d = shapes.duplicate(ob, name or (ob.name + "_placed"))
    d.data.transform(Matrix.Translation(Vector(at)) @ Matrix.Rotation(math.radians(yaw), 4, "Z"))
    d.data.update()
    return d
