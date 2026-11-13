"""Imports the art team's exports (C:\\ttd\\export\\<category>\\<id>.glb + <id>.json) for the game.

For every .glb:
  - one Nanite static mesh  /Game/Generated/Assets/<category>/<id>/SM_<id>
  - every material slot re-parented to a master material by its slot-name prefix
    (docs/art/asset-contract.md):  m_ -> M_Asset (snow),  nosnow_ -> M_AssetNoSnow,
    glass_ -> M_Glass,  foliage_ -> M_Foliage,  emit_ -> M_Emit
    keeping the imported base colour, normal and ORM textures. Vertex colour multiplies base colour.
  - an entry in Content/Data/assets.json (what the game reads to find meshes, parts and anchors),
    with the measured axis mapping from the sidecar's Blender bounds to the Unreal bounds.

Unchanged files are skipped (the .glb's modification time is remembered on the mesh), so this is
cheap to rerun after the art team exports again.

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py [id-prefix or category/ ...] [--force] [--rematerial]

--force imports everything again; --rematerial keeps unchanged meshes and only rebuilds their material instances.
"""
import json
import os
import sys
import time

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import ASSET_TOOLS, EAL, EXPORT_DIR, GEN, MAT, MEL, PROJECT_DIR, get_or_create, import_file, load, log, make_instance  # noqa: E402

ASSETS = f"{GEN}/Assets"
# WB_MANIFEST: write the manifest somewhere else (an import running in a second checkout writes the first one's).
MANIFEST = os.environ.get("WB_MANIFEST") or os.path.join(PROJECT_DIR, "Content", "Data", "assets.json")
PREFIX_MASTER = [("nosnow_", "M_AssetNoSnow"), ("glass_", "M_Glass"), ("foliage_", "M_Foliage"), ("emit_", "M_Emit"), ("m_", "M_Asset")]
EVERGREEN_WORDS = ("spruce", "conifer", "pine", "fir", "needle", "evergreen", "ivy", "yew", "holly")
BLOSSOM_WORDS = ("blossom",)


def master_for(slot):
    low = slot.lower()
    for prefix, master in PREFIX_MASTER:
        if low.startswith(prefix):
            return master, prefix
    return "M_Asset", ""


def texture_params(material):
    """What an imported glTF material carries: {role: texture}, plus factors when present."""
    found = {}
    if not isinstance(material, unreal.MaterialInstanceConstant):
        return found, {}
    for name in MEL.get_texture_parameter_names(material):
        tex = MEL.get_material_instance_texture_parameter_value(material, name)
        low = str(name).lower()
        path = tex.get_path_name() if tex is not None else ""
        # Not the defaults of a master or of Interchange's own materials: only what the asset brought.
        if tex is None or "/Engine/" in path or "/Interchange" in path or "/Generated/Textures/" in path:
            continue
        if "basecolor" in low or "diffuse" in low:
            found["BaseColor"] = tex
        elif "normal" in low:
            found["Normal"] = tex
        elif "rough" in low or "metal" in low or "occlusion" in low or "orm" in low:
            found.setdefault("ORM", tex)
        elif "emissive" in low:
            found.setdefault("Emissive", tex)
    factors = {}
    for name in MEL.get_vector_parameter_names(material):
        # Only the colour factor itself: glTF materials also carry vectors such as the base colour
        # texture's offset, scale and rotation, and a rotation of zero is not a black tint.
        if str(name).lower() in ("basecolorfactor", "basecolor", "base color factor"):
            factors["Tint"] = MEL.get_material_instance_vector_parameter_value(material, name)
    for name in MEL.get_scalar_parameter_names(material):
        low = str(name).lower()
        if "roughnessfactor" in low:
            factors["RoughnessFactor"] = MEL.get_material_instance_scalar_parameter_value(material, name)
        elif "metallicfactor" in low:
            factors["MetallicFactor"] = MEL.get_material_instance_scalar_parameter_value(material, name)
    return found, factors


def axis_mapping(sidecar, mesh):
    """Compares the sidecar's Blender bounds (metres) with the imported mesh's bounds (cm) and names the mapping."""
    b = sidecar.get("bounds")
    if not b:
        return None
    box = mesh.get_bounding_box()
    ue_min = [box.min.x, box.min.y, box.min.z]
    ue_max = [box.max.x, box.max.y, box.max.z]
    bl_min, bl_max = b["min"], b["max"]
    best = None
    # candidate: Unreal axis a takes sign * Blender axis src
    for name, m in (("(x, -y, z)", ((0, 1), (1, -1), (2, 1))), ("(x, y, z)", ((0, 1), (1, 1), (2, 1))), ("(-x, y, z)", ((0, -1), (1, 1), (2, 1))),
                    ("(-x, -y, z)", ((0, -1), (1, -1), (2, 1))), ("(y, x, z)", ((1, 1), (0, 1), (2, 1))), ("(-y, x, z)", ((1, -1), (0, 1), (2, 1))),
                    ("(y, -x, z)", ((1, 1), (0, -1), (2, 1))), ("(-y, -x, z)", ((1, -1), (0, -1), (2, 1)))):
        err = 0.0
        for axis, (src, sign) in enumerate(m):
            lo, hi = bl_min[src] * sign * 100.0, bl_max[src] * sign * 100.0
            lo, hi = min(lo, hi), max(lo, hi)
            err += abs(lo - ue_min[axis]) + abs(hi - ue_max[axis])
        if best is None or err < best[1]:
            best = (name, err)
    return {"mapping": best[0], "error_cm": round(best[1], 1), "ue_min": [round(v, 1) for v in ue_min], "ue_max": [round(v, 1) for v in ue_max]}


def assign_materials(mesh, asset_id, folder, sidecar):
    """One instance of a master per slot, with the textures the slot's current material carries."""
    slots = mesh.get_editor_property("static_materials")
    low_id = asset_id.lower()
    for index, slot in enumerate(slots):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        current = slot.get_editor_property("material_interface")
        # Interchange names the slot after the glTF material; fall back to the material's own name.
        name = slot_name if slot_name and slot_name != "None" else (current.get_name() if current else f"slot{index}")
        master_name, prefix = master_for(name)
        textures, factors = texture_params(current)
        scalars, vectors = {}, {}
        if "Tint" in factors:
            c = factors["Tint"]
            vectors["Tint"] = (c.r, c.g, c.b, 1.0)
            if abs(c.r - 1) + abs(c.g - 1) + abs(c.b - 1) > 0.01:
                log(f"IMPORT_NOTE {asset_id}.{name}: base colour factor ({c.r:.2f}, {c.g:.2f}, {c.b:.2f})")
        if "ORM" not in textures:
            scalars["RoughnessScale"] = factors.get("RoughnessFactor", 0.8)
            scalars["MetallicScale"] = factors.get("MetallicFactor", 0.0)
            scalars["OcclusionStrength"] = 0.0
        if master_name == "M_Foliage":
            evergreen = bool(sidecar.get("evergreen")) or any(w in low_id or w in name.lower() for w in EVERGREEN_WORDS)
            scalars["Evergreen"] = 1.0 if evergreen else 0.0
            scalars["CanBlossom"] = 1.0 if any(w in low_id or w in name.lower() for w in BLOSSOM_WORDS) else 0.0
        params = {k: textures[k] for k in ("BaseColor", "Normal", "ORM") if k in textures}
        mi = make_instance(unreal.load_asset(f"{MAT}/{master_name}"), folder, f"MI_{asset_id}_{name}", scalars=scalars, vectors=vectors, textures=params)
        mesh.set_material(index, mi)


def import_one(category, asset_id, glb, sidecar, force, rematerial):
    folder = f"{ASSETS}/{category}/{asset_id}"
    mesh_path = f"{folder}/SM_{asset_id}"
    stamp = str(int(os.path.getmtime(glb)))
    mesh = load(mesh_path)
    if mesh is not None and not force and EAL.get_metadata_tag(mesh, "wb_src_mtime") == stamp:
        if rematerial:
            # Same mesh, new material instances (after the master materials or this script changed).
            assign_materials(mesh, asset_id, folder, sidecar)
            EAL.save_directory(folder, only_if_is_dirty=True, recursive=True)
        return mesh, False
    if EAL.does_directory_exist(folder):
        EAL.delete_directory(folder)
    assets = import_file(glb, folder)
    meshes = [a for a in assets if isinstance(a, unreal.StaticMesh)]
    if not meshes:
        log(f"IMPORT_FAIL {asset_id}: no static mesh in {glb} ({len(assets)} objects)")
        return None, False
    if len(meshes) > 1:
        log(f"IMPORT_NOTE {asset_id}: {len(meshes)} meshes in the file; using the largest (the contract says one mesh per file)")
        meshes.sort(key=lambda m: -m.get_num_triangles(0))
    mesh = meshes[0]
    if mesh.get_path_name().split(".")[0] != mesh_path:
        EAL.rename_asset(mesh.get_path_name().split(".")[0], mesh_path)
        mesh = unreal.load_asset(mesh_path)

    assign_materials(mesh, asset_id, folder, sidecar)

    # Nanite. Interchange turns it on at import; only touch the mesh (and rebuild it) if it did not.
    settings = mesh.get_editor_property("nanite_settings")
    if not settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", True)
        mesh.set_editor_property("nanite_settings", settings)
    EAL.set_metadata_tag(mesh, "wb_src_mtime", stamp)
    EAL.save_directory(folder, only_if_is_dirty=False, recursive=True)
    return mesh, True


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    force = "--force" in sys.argv
    rematerial = "--rematerial" in sys.argv
    t0 = time.time()
    manifest = {}
    if os.path.exists(MANIFEST):
        try:
            manifest = json.load(open(MANIFEST)).get("assets", {})
        except Exception:
            manifest = {}
    done = skipped = failed = 0
    mappings = {}
    os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
    for category in sorted(os.listdir(EXPORT_DIR)):
        cat_dir = os.path.join(EXPORT_DIR, category)
        if not os.path.isdir(cat_dir):
            continue
        for f in sorted(os.listdir(cat_dir)):
            if not f.endswith(".glb"):
                continue
            asset_id = f[:-4]
            if args and not any(asset_id.startswith(a) or a == category + "/" for a in args):
                continue
            side_path = os.path.join(cat_dir, asset_id + ".json")
            sidecar = json.load(open(side_path)) if os.path.exists(side_path) else {}
            try:
                mesh, fresh = import_one(category, asset_id, os.path.join(cat_dir, f), sidecar, force, rematerial)
            except Exception as e:  # keep going: one bad export must not block the rest
                log(f"IMPORT_FAIL {asset_id}: {e}")
                mesh, fresh = None, False
            if mesh is None:
                failed += 1
                continue
            entry = {"mesh": mesh.get_path_name(), "category": category, "sidecar": sidecar}
            axes = axis_mapping(sidecar, mesh)
            if axes:
                entry["axes"] = axes
                mappings[axes["mapping"]] = mappings.get(axes["mapping"], 0) + 1
            manifest[asset_id] = entry
            if fresh:
                done += 1
                if done % 8 == 0:      # a long import that is interrupted keeps what it did
                    json.dump({"assets": manifest}, open(MANIFEST, "w"), indent=1)
                slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
                log(f"imported {category}/{asset_id}: {mesh.get_num_triangles(0)} tris, slots {slots}, axes {axes['mapping'] if axes else '?'} (error {axes['error_cm'] if axes else '?'} cm)")
            else:
                skipped += 1
    os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
    json.dump({"assets": manifest}, open(MANIFEST, "w"), indent=1)
    log(f"axis mappings seen: {mappings}")
    log(f"IMPORT_ASSETS_OK imported {done}, unchanged {skipped}, failed {failed}, manifest {len(manifest)} assets, {time.time() - t0:.0f} s")


main()
