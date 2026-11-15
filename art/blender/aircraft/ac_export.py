"""Weathering story, export and review renders of one aircraft (called by ac_build.py).

The story (vertex colour, multiplied over the baked occlusion by kit.weather) is written from the aircraft's own shape:
exhaust soot behind every engine, oil under radial cowls, a grey film on the belly that thickens aft of the wing and is
streaked fore and aft by the airflow, grime on leading edges, faded panels, rain streaks under the windows, scuffed
walkways at the wing roots. Patterns are the shared GPT-image overlays (C:\\ttd\\weather\\overlays) sampled at the vertices.
"""
import math
import os

import bpy
import numpy as np
from mathutils import Matrix, Vector

import ac_kit as K
import rs
import standards as S
from lib import shapes

CATEGORY = "aircraft"
TEX = os.environ.get("TTD_TEXTURES", r"C:\ttd\textures")

# slot: (texture, albedo gain, normal strength, roughness spread, rotate)
SURFACES = {
    "m_air_paint": ("film_aged", 0.15, 0.02, 0.5, False),
    "m_air_livery": ("film_aged", 0.15, 0.02, 0.5, False),
    "m_air_paint_grey": ("film_aged", 0.40, 0.10, 0.8, False),
    "m_air_paint_light": ("film_aged", 0.35, 0.08, 0.7, False),
    "m_air_paint_dark": ("film_aged", 0.45, 0.12, 0.8, False),
    "m_air_composite": ("film_aged", 0.12, 0.02, 0.4, False),
    "m_air_alu": ("alu_skin_weathered", 0.85, 0.10, 1.0, False),
    "m_air_alu_dull": ("alu_skin_weathered", 0.90, 0.12, 1.0, False),
    "m_air_spinner": ("alu_skin_weathered", 0.70, 0.08, 0.8, False),
    "m_air_fabric": ("doped_fabric", 0.90, 0.25, 0.8, False),
    "m_air_fabric_tape": ("doped_fabric", 0.80, 0.25, 0.8, False),
    "m_air_livery_fabric": ("doped_fabric", 0.45, 0.2, 0.7, False),
    "m_air_fabric_dark": ("doped_fabric", 0.70, 0.25, 0.8, False),
    "m_air_wood": ("timber_dark", 0.45, 0.30, 0.5, False),
    "m_air_engine": ("paint_enamel_worn", 0.55, 0.30, 1.0, False),
    "m_air_metal_hot": ("cinder_ash", 0.45, 0.30, 0.6, False),
}


def install_surfaces():
    import surf
    import ac_livery
    SURFACES.update(ac_livery.SURFACES)
    surf.SURFACES.update(SURFACES)
    orig = surf.find

    def find(name):
        d = os.path.join(TEX, "aircraft", name)
        e = surf._lib_index("aircraft").get(name)
        if e and os.path.exists(os.path.join(d, "albedo.png")):
            return d, e
        return orig(name)
    surf.find = find
    return surf


# ================================================================ the story

def _pn(ob):
    me = ob.data
    n = len(me.vertices)
    P = np.empty(n * 3, np.float32)
    N = np.empty(n * 3, np.float32)
    me.vertices.foreach_get("co", P)
    me.vertex_normals.foreach_get("vector", N)
    return P.reshape(-1, 3).astype(np.float64), N.reshape(-1, 3).astype(np.float64)


def tell(body, B):
    import story
    st = B.story or {}
    ss = story.ss
    smp = story.sample
    P, N = _pn(body)
    lo, hi = P.min(0), P.max(0)
    L = hi[1] - lo[1]
    age = st.get("age", 0.5)

    # panels: each sheet a little more or less chalked or soiled than its neighbours, cut where the lap joints are
    pan = getattr(B, "panel", None)

    def panels(P, N):
        if pan:
            y0, pitch, longs = pan
            cy = np.floor((P[:, 1] - y0) / pitch)
            zc = np.array(sorted(longs))
            fz = (P[:, 2] - lo[2]) / max(hi[2] - lo[2], 1e-6) * 2 - 1
            cz = np.searchsorted(zc, fz)
        else:
            cy = np.floor(P[:, 1] / 1.55 + 0.37 * np.floor(P[:, 2] / 1.1))
            cz = np.floor(P[:, 2] / 1.1)
        cx = np.floor(P[:, 0] / 2.2) + 3 * (P[:, 0] > 0)
        h = np.sin(cy * 12.9898 + cz * 78.233 + cx * 37.719) * 43758.5453
        r = h - np.floor(h)
        return (0.015 + 0.075 * r ** 2) * age
    story.mark(body, panels, (0.74, 0.73, 0.71))

    # grime in the panel edges and round fasteners: fine speckle, heavier low down
    def speckle(P, N):
        lowk = 0.5 + 0.5 * ss(lo[2] + 0.6 * (hi[2] - lo[2]), lo[2], P[:, 2])
        return np.clip(0.18 * age * lowk * ss(0.45, 0.85, smp("dust_speckle", P[:, 0] / 1.7 + P[:, 2] * 0.21, P[:, 1] / 1.7)), 0, 0.4)
    story.mark(body, speckle, (0.5, 0.48, 0.45))

    # a film of dust and exhaust on every upward face, streaked fore and aft by the airflow
    def film(P, N):
        up = ss(0.2, 0.9, N[:, 2])
        st = 0.25 + 0.9 * smp("streaks_rain", P[:, 0] / 3.0 + 0.1, P[:, 1] / 14.0)
        return np.clip(0.12 * age * up * st, 0.0, 0.25)
    story.mark(body, film, (0.56, 0.54, 0.50))

    # belly film: grey-brown, thickening aft of the wing, streaked fore and aft
    yw = st.get("wing_y", 0.0)

    def belly(P, N):
        down = ss(-0.05, -0.65, N[:, 2])
        aft = 0.45 + 0.55 * ss(yw - 2.0, yw + 6.0, P[:, 1])
        streak = 0.35 + 0.9 * smp("streaks_rain", P[:, 0] / 5.0 + 0.3, P[:, 1] / 9.0)
        return np.clip(0.7 * age * down * aft * streak, 0.0, 0.7)
    story.mark(body, belly, (0.42, 0.39, 0.35))

    # leading edges and the nose: insects and grit
    def front(P, N):
        f = ss(-0.45, -0.92, N[:, 1])
        return 0.35 * age * f * (0.5 + 0.8 * smp("dust_speckle", P[:, 0] / 1.3, P[:, 2] / 1.3))
    story.mark(body, front, (0.62, 0.58, 0.52))

    # exhaust: soot downstream of each engine; jets streak the tail cone, props the nacelle and the wing top behind it
    for ex in st.get("exhaust", []):
        c, r = np.array(ex[0], np.float64), ex[1]
        ey = ex[2] if len(ex) > 2 else c[1] + r * 2.5

        def soot(P, N, c=c, r=r, ey=ey):
            dy = P[:, 1] - ey
            lat = np.hypot(P[:, 0] - c[0], (P[:, 2] - c[2]) * 0.7)
            on = (dy > -0.3) * np.exp(-np.clip(dy, 0, None) / (5.0 + 8.0 * r)) * np.exp(-lat / (1.2 + 1.8 * r))
            return np.clip(1.25 * on * (0.5 + 0.8 * smp("soot", P[:, 0] / 2.0, P[:, 1] / 4.0)), 0.0, 0.8)
        story.mark(body, soot, (0.30, 0.29, 0.28))

    # oil under radial cowls: dark runs along the bottom of each nacelle
    for (c, r) in st.get("oil", []):
        c = np.array(c, np.float64)

        def oil(P, N, c=c, r=r):
            dy = P[:, 1] - (c[1] + 0.2)
            lat = np.abs(P[:, 0] - c[0])
            low = (P[:, 2] < c[2] - 0.2 * r) * ss(-0.1, -0.6, N[:, 2])
            run = (dy > 0) * np.exp(-dy / 3.0) * np.exp(-lat / (0.6 * r))
            return np.clip(0.9 * run * low * (0.4 + 1.0 * smp("streaks_leak", P[:, 0] / 1.5, P[:, 1] / 3.0)), 0.0, 0.85)
        story.mark(body, oil, (0.22, 0.19, 0.16))

    # rain under the windows and the door sills
    zw = st.get("window_z")
    if zw:
        def rain(P, N):
            side = np.abs(N[:, 0]) > 0.5
            band = ss(zw, zw - 0.15, P[:, 2]) * ss(zw - 1.2, zw - 0.3, P[:, 2])
            return 0.55 * age * side * band * smp("streaks_rain", P[:, 1] / 2.0, P[:, 2] / 2.0)
        story.mark(body, rain, (0.62, 0.62, 0.62))

    # wing tops: a dull film streaked chordwise, scuffed near the root
    zwing = st.get("wing_z")
    if zwing is not None:
        def wtop(P, N):
            on_wing = (np.abs(P[:, 0]) > st.get("root_x", 1.7) * 0.9)          # the wing, not a crown that happens to sit at its height
            up = ss(0.6, 0.95, N[:, 2]) * (np.abs(P[:, 2] - zwing) < 1.2) * on_wing
            root = np.exp(-np.maximum(np.abs(P[:, 0]) - st.get("root_x", 1.7), 0.0) / 2.0)
            return np.clip(age * up * (0.10 * smp("streaks_rain", P[:, 0] / 6.0, P[:, 1] / 2.5) + 0.18 * root * smp("grunge_blotch", P[:, 0] / 2.0, P[:, 1] / 2.0)), 0, 0.4)
        story.mark(body, wtop, (0.55, 0.53, 0.50))

    # walkway scuffs and grime where wing meets fuselage (people, fuel hoses, de-icing, water pooling at the root)
    if zwing is not None:
        rx = st.get("root_x", 1.7)

        def root(P, N):
            ax = np.abs(P[:, 0])
            chord = (np.abs(P[:, 1] - st.get("wing_y", 0.0)) < st.get("wing_c", 4.5))   # along the root's chord only
            near = np.exp(-np.abs(ax - rx) / 0.9) * (np.abs(P[:, 2] - zwing) < 1.4) * chord
            walk = (ax > rx) * (ax < rx + 2.6) * ss(0.7, 0.95, N[:, 2]) * (np.abs(P[:, 2] - zwing) < 1.0)
            return np.clip(0.55 * near * smp("grunge_blotch", P[:, 0] / 1.2, P[:, 1] / 1.2) + 0.45 * walk * (0.5 + smp("dust_speckle", P[:, 0], P[:, 1])), 0, 0.7)
        story.mark(body, root, (0.40, 0.38, 0.36))

    # intake lips and spinners: the grime the air brings
    for c, r, k in getattr(B, "engines", []):
        c = np.array(tuple(c), np.float64)

        def lip(P, N, c=c, r=r):
            d = np.hypot(P[:, 0] - c[0], P[:, 2] - c[2])
            front = (np.abs(P[:, 1] - (c[1] - r * 2.5)) < r * 2.5) * ss(-0.2, -0.8, N[:, 1])
            return np.clip(0.6 * front * (d < r * 1.15) * (0.5 + smp("dust_speckle", P[:, 0] / 0.8, P[:, 2] / 0.8)), 0, 0.6)
        story.mark(body, lip, (0.45, 0.43, 0.41))

    # hydraulic and brake stains round the main gear bays
    for g in st.get("gear", []):
        g = np.array(g, np.float64)

        def hyd(P, N, g=g):
            d = np.hypot(P[:, 0] - g[0], P[:, 1] - g[1])
            return np.clip(0.6 * np.exp(-d / 1.4) * ss(0.2, -0.5, N[:, 2]) * (0.4 + smp("oil_grease", P[:, 0] / 1.5, P[:, 1] / 1.5)), 0, 0.7)
        story.mark(body, hyd, (0.40, 0.36, 0.30))


# ================================================================ export

def finish(B, body, parts, a):
    from ttd import wb
    import kit
    surf = install_surfaces()
    copies = [bpy.data.objects[e["_review_copy"]] for _, _, e in parts.values() if "_review_copy" in e]
    if B.pitch:
        objs = [body] + [o for o, _, _ in parts.values() if o] + copies
        M = K.pitch_about(objs, B.pitch_pivot, B.pitch)
        R = M.to_3x3()
        for mid in list(parts):
            ob, pv, e = parts[mid]
            for k in ("axis", "retract_axis"):
                if k in e:
                    e[k] = [round(v, 4) for v in (R @ Vector(e[k]))]
            parts[mid] = (ob, M @ pv, e)
        B.anchors = {k: tuple(M @ Vector(v)) for k, v in B.anchors.items()}
        B.info["ground_pitch_deg"] = B.pitch
        B.info["pitch_pivot"] = [round(v, 3) for v in B.pitch_pivot]
        lo, _ = shapes.bounds([body])
    if not a.get("nostory"):
        tell(body, B)
    meshes = {mid: ob for mid, (ob, _, _) in parts.items() if ob}
    for c in copies:
        c.hide_render = True
    kit.weather(body, meshes, [], None, strength=0.5, floor=0.5, samples=int(a.get("ao", 24)))
    K.decal_colours_from_skin(body)
    entries = []
    shared = {}
    for mid, (ob, pv, e) in parts.items():
        src = e.get("mesh", mid)
        ent = {"mesh": src, "kind": e["kind"], "at": [round(v, 4) for v in pv]}
        for k, v in e.items():
            if k not in ("kind", "mesh", "objs", "_review_copy"):
                ent[k] = v
        if e.get("rotate_y_deg"):
            ent["rotate_y_deg"] = e["rotate_y_deg"]
        entries.append(ent)
        if ob is not None:
            shared.setdefault(src, ob)
    lo, hi = shapes.bounds([body])
    info = dict(B.info)
    info["height"] = round(hi.z, 2)
    info["bounds_note"] = "z = 0 is the ground under the wheels, gear down"
    info["surfaces"] = surf.table([m.name for m in body.data.materials if m])
    info["material_params"] = {m.name: {"base_color_linear": list(S.MATERIALS[m.name][0]), "roughness": S.MATERIALS[m.name][1], "metallic": S.MATERIALS[m.name][2]}
                               for m in body.data.materials if m and m.name in S.MATERIALS}
    info["shared_part_meshes"] = sorted(k for k in shared if sum(1 for e in entries if e["mesh"] == k) > 1)
    info["age"] = B.story.get("age", 0.5)
    drawn = shapes.tri_count(body) + sum(shapes.tri_count(shared[e["mesh"]]) for e in entries)
    info["tris_all_parts_drawn"] = int(drawn)
    notes = B.info.get("notes", "") + (" COLOR_0 (linear, grey only) = baked ambient occlusion times the story (soot, belly film, oil, rain);"
                                       " multiply base colour by its RGB; A is 0 and is not opacity. Parts are modelled at their pivots (at); a gear part"
                                       " retracts by turning retract_deg about retract_axis through its pivot; hide it once retracted.")
    info.pop("notes", None)
    if not a.get("noexport"):
        done = set()
        for mid, (ob, pv, e) in parts.items():
            src = e.get("mesh", mid)
            if src in done or ob is None:
                continue
            done.add(src)
            cp = shapes.duplicate(ob, src + "_x")
            if e.get("export_origin") is not None:
                K.at_origin(cp, e["export_origin"])
            else:
                K.at_origin(cp, pv)
            cp.name = src
            wb.export_asset(cp, src, CATEGORY, ground=False, notes=f"moving part of {B.id}: {e.get('note', '')}; origin at its pivot",
                            extra={"part_of": B.id, "surfaces": surf.table([m.name for m in cp.data.materials if m]), "age": info["age"]},
                            vertex_color="ACTIVE", part_kind=e["kind"], wmask_ground_z=None)
            shapes.remove(cp)
        wb.export_asset(body, B.id, CATEGORY, length=B.info["length"], parts=entries, anchors=B.anchors, ground=False, notes=notes, extra=info,
                        vertex_color="ACTIVE")
    surf.dress(True, True)
    glass_opaque()
    return entries


def glass_opaque():
    """Review renders: cabin and cockpit glass as the game draws it (opaque, dark, glossy), not see-through."""
    for name in ("glass_cabin", "glass_cockpit", "glass_window", "glass_tower"):
        m = bpy.data.materials.get(name)
        if not m or not m.use_nodes:
            continue
        b = m.node_tree.nodes.get("Principled BSDF")
        if b:
            b.inputs["Alpha"].default_value = 1.0
            b.inputs["Roughness"].default_value = 0.06
            b.inputs["Metallic"].default_value = 0.0
        try:
            m.surface_render_method = "DITHERED"
        except Exception:  # noqa: BLE001
            pass


def review(B, body, parts, a, tint=(0.02, 0.05, 0.16), shots=("far", "near")):
    """Game-camera renders on the review ground, with the company colour as a sample tint."""
    from ttd import wb
    m = bpy.data.materials.get("m_air_livery")
    if m:
        bsdf = m.node_tree.nodes.get("Principled BSDF")
        mix = m.node_tree.nodes.get("rs_mix")
        if bsdf.inputs["Base Color"].links:
            # multiply the tint into whatever feeds the colour
            pass
        S.MATERIALS["m_air_livery"] = (tint, 0.36, 0.0)
        import surf
        surf.dress(True, True)
        glass_opaque()
    bpy.context.scene.cycles.texture_limit_render = "1024"
    objs = [body] + [o for o, _, e in parts.values() if o and e.get("kind") != "rotor_disc"]
    for _, _, e in parts.values():
        if "_review_copy" in e and e.get("kind") != "rotor_disc":
            c = bpy.data.objects[e["_review_copy"]]
            c.hide_render = False
            objs.append(c)
    for o, _, e in parts.values():
        if o and e.get("kind") == "rotor_disc":
            o.hide_render = True
    if not a.get("nowx"):          # the shared weathering layer as the game draws it, with the exported mask
        from weather import preview
        from ttd import wb as _wb
        mask = os.path.join(_wb.export_dir(), CATEGORY, B.id + "_wmask.png")
        try:
            preview.apply(body, age=B.story.get("age", 0.5), damp=0.3, soot=0.4, seed=7, category="aircraft",
                          mask=mask if os.path.exists(mask) and "wmask" in body.data.uv_layers else None, anchors=B.anchors)
        except Exception as e:  # noqa: BLE001
            print("preview failed:", e)
        glass_opaque()
    ground = meadow_ground(600.0) if B.info.get("runway") == "grass" else review_ground(False)
    out = []
    samples = int(a.get("samples", 64))
    for shot in shots:
        p = wb.out(f"{B.id}_{shot}.jpg")
        k = max(1.0, B.info["length"] / 33.0)
        if shot == "low":
            sh = (40.0 * k, 85.0, 4.0, 12.0)
        elif shot == "top":
            sh = (90.0 * k, 135.0, 2.8, 62.0)
        elif shot == "far":
            sh = (150.0 * k, 135.0, 1.4 * k, 40.0)
        elif shot == "near":
            sh = (30.0 * k, 85.0, 2.0 * k, 32.0)
        else:
            sh = shot
        wb.gamecam(objs, p, shot=sh, samples=samples, ground=False)
        out.append(p)
    shapes.remove(ground)
    return out


def meadow_ground(size=1400.0):
    """Grass round the airport: the world library's two meadow photographs blended by a large soft noise."""
    bpy.ops.mesh.primitive_plane_add(size=size, location=(0, 0, -0.005))
    g = bpy.context.active_object
    g.name = "_ac_meadow"
    m = bpy.data.materials.new("_ac_meadow")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    cols = []
    for name, cov in (("grass_flock_a", 7.2), ("grass_flock_b", 5.4)):
        d = os.path.join(TEX, "world", name)
        mp = nt.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = (1.0 / cov, 1.0 / cov, 1.0)
        nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
        tx = nt.nodes.new("ShaderNodeTexImage")
        p = os.path.join(d, "albedo.png")
        if os.path.exists(p):
            tx.image = bpy.data.images.load(p, check_existing=True)
        nt.links.new(mp.outputs["Vector"], tx.inputs["Vector"])
        cols.append(tx.outputs["Color"])
    nz = nt.nodes.new("ShaderNodeTexNoise")
    nz.inputs["Scale"].default_value = 0.012
    nz.inputs["Detail"].default_value = 4.0
    nt.links.new(tc.outputs["Object"], nz.inputs["Vector"])
    ramp = nt.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].position = 0.42
    ramp.color_ramp.elements[1].position = 0.58
    nt.links.new(nz.outputs["Fac"], ramp.inputs["Fac"])
    mix = nt.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    nt.links.new(ramp.outputs["Color"], mix.inputs[0])
    nt.links.new(cols[0], mix.inputs[6])
    nt.links.new(cols[1], mix.inputs[7])
    nt.links.new(mix.outputs[2], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.95
    g.data.materials.append(m)
    return g


def review_ground(grass=False, size=600.0):
    """A 600 m plane of apron concrete (or airfield grass) from this area's texture library, 4 m slabs on the grid."""
    name = "grass_airfield" if grass else "apron_concrete_stained"
    d = os.path.join(TEX, "aircraft", name)
    if not os.path.exists(os.path.join(d, "albedo.png")):
        d = os.path.join(TEX, "world", "pasture")
    bpy.ops.mesh.primitive_plane_add(size=size, location=(0, 0, -0.005))
    g = bpy.context.active_object
    g.name = "_ac_ground"
    m = bpy.data.materials.new("_ac_ground")
    m.use_nodes = True
    nt = m.node_tree
    bsdf = nt.nodes["Principled BSDF"]
    tc = nt.nodes.new("ShaderNodeTexCoord")
    mp = nt.nodes.new("ShaderNodeMapping")
    cov = 8.0 if os.path.basename(d) != "pasture" else 10.8
    mp.inputs["Scale"].default_value = (1.0 / cov, 1.0 / cov, 1.0)
    mp.inputs["Location"].default_value = (2.0 / cov, 2.0 / cov, 0.0)
    nt.links.new(tc.outputs["Object"], mp.inputs["Vector"])
    for f, inp, data in (("albedo.png", "Base Color", False), ("normal.png", None, True)):
        pth = os.path.join(d, f)
        if not os.path.exists(pth):
            continue
        im = bpy.data.images.load(pth, check_existing=True)
        if data:
            im.colorspace_settings.name = "Non-Color"
        tx = nt.nodes.new("ShaderNodeTexImage")
        tx.image = im
        nt.links.new(mp.outputs["Vector"], tx.inputs["Vector"])
        if inp:
            nt.links.new(tx.outputs["Color"], bsdf.inputs[inp])
        else:
            nm = nt.nodes.new("ShaderNodeNormalMap")
            nm.inputs["Strength"].default_value = 0.6
            nt.links.new(tx.outputs["Color"], nm.inputs["Color"])
            nt.links.new(nm.outputs["Normal"], bsdf.inputs["Normal"])
    bsdf.inputs["Roughness"].default_value = 0.85
    g.data.materials.append(m)
    return g
