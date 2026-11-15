"""Imports the art team's exports (<category>\\<id>.glb + <id>.json) for the game.

Where an asset comes from: its weathered mirror in C:\\ttd\\weather\\export\\<category>\\ (the same .glb with
the extra UV layer "wmask", <id>_wmask.png and a sidecar with a "wmask" entry) when that is as new as the
original in C:\\ttd\\export\\<category>\\ or newer, otherwise the original (new exports carry their mask
themselves).

For every .glb:
  - one Nanite static mesh  /Game/Generated/Assets/<category>/<id>/SM_<id>
  - every material slot gets an instance of a master material chosen by its slot-name prefix
    (docs/art/asset-contract.md):  m_ -> M_Asset (snow),  nosnow_ -> M_AssetNoSnow,
    glass_ -> M_Glass,  foliage_ -> M_Foliage,  emit_ -> M_Emit
    with the slot's base colour, normal and ORM textures and its glTF factors (read from the .glb
    itself). Vertex colour multiplies base colour.
  - the weathering (docs/art/weathering.md): the mask as a linear texture on the UV channel the sidecar
    names, the class numbers of recipe.json by slot name, the ground height, the soot sources from the
    smoke, chimney_* and soot_* anchors, world-space layout for pieces that chain, a suggested age.
  - textures that several assets embed (a kit's brick, slate, trim sheet) are kept once, under
    /Game/Generated/Textures/Kit/T_<slot>_<role>_<hash of the image>, not once per .glb.
  - an entry in Content/Data/assets.json (what the game reads to find meshes, parts and anchors),
    with the measured axis mapping from the sidecar's Blender bounds to the Unreal bounds.

Incremental: what was imported from which file is remembered in Content/Data/import_state.json, so a
rerun after the art team exports ten assets again loads and builds those ten and nothing else. An asset
whose mesh is unchanged but whose mask, sidecar, or the weathering recipe changed only gets new material
instances.

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_assets.py [id-prefix or category/ ...] [--force] [--rematerial]

--force imports everything again; --rematerial keeps unchanged meshes and rebuilds their material instances.
"""
import hashlib
import json
import os
import struct as pystruct
import sys
import time

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import (ASSET_TOOLS, EAL, EXPORT_DIR, GEN, MAT, MEL, PROJECT_DIR, TEX, TEXTURE_DIR, get_or_create, import_file, import_texture,  # noqa: E402
                         load, log, make_instance)
import wb_life  # noqa: E402
import wb_weather  # noqa: E402

ASSETS = f"{GEN}/Assets"
KIT = f"{TEX}/Kit"
WEATHER_EXPORT = os.path.join(wb_weather.WEATHER_DIR, "export")
# WB_EXTRA_EXPORT: more export roots (separated by ";"), laid out like C:\\ttd\\export. For pipeline fixtures that must
# never sit among the art (game/Tools/Life/vat_test_bake.py).
EXTRA_EXPORT = [d for d in os.environ.get("WB_EXTRA_EXPORT", "").split(";") if d and os.path.isdir(d)]
# WB_MANIFEST: write the manifest somewhere else (an import running in a second checkout writes the first one's).
MANIFEST = os.environ.get("WB_MANIFEST") or os.path.join(PROJECT_DIR, "Content", "Data", "assets.json")
STATE = os.path.join(os.path.dirname(MANIFEST), "import_state.json")
PREFIX_MASTER = [("nosnow_", "M_AssetNoSnow"), ("glass_", "M_Glass"), ("foliage_", "M_Foliage"), ("emit_", "M_Emit"), ("m_", "M_Asset")]
WEATHERED_MASTERS = ("M_Asset", "M_AssetNoSnow", "M_AssetBend", "M_Glass")
EVERGREEN_WORDS = ("spruce", "conifer", "pine", "fir", "needle", "evergreen", "ivy", "yew", "holly")
BLOSSOM_WORDS = ("blossom",)
MATERIAL_REV = "wx8"       # bump when this script builds material instances differently
IMPORT_REV = "2"           # bump when it imports meshes differently (everything is imported again)
# The static mesh subsystem does not exist in a commandlet; the older library does the same there.
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) or unreal.EditorStaticMeshLibrary


def master_for(slot):
    low = slot.lower()
    for prefix, master in PREFIX_MASTER:
        if low.startswith(prefix):
            return master, prefix
    return "M_Asset", ""


def material_rev():
    with open(wb_weather.RECIPE_PATH, "rb") as f:
        return MATERIAL_REV + "/" + hashlib.md5(f.read()).hexdigest()[:8]


def pick_source(category, asset_id, root=EXPORT_DIR):
    """(glb, sidecar path, mask png or None, 'mirror' or 'original')."""
    orig = os.path.join(root, category, asset_id + ".glb")
    mirror = os.path.join(WEATHER_EXPORT, category, asset_id + ".glb")
    use_mirror = root == EXPORT_DIR and os.path.exists(mirror) and (not os.path.exists(orig) or os.path.getmtime(mirror) >= os.path.getmtime(orig))
    glb = mirror if use_mirror else orig
    return glb, glb[:-4] + ".json", "mirror" if use_mirror else "original"


def read_sidecar(path):
    if not os.path.exists(path):
        return {}
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def file_sig(path):
    if not path or not os.path.exists(path):
        return None
    st = os.stat(path)
    return [int(st.st_mtime), st.st_size]


def read_glb_materials(path, hash_images):
    """What the file itself says about its materials: {name: {tint, rough, metal, images: {role: md5}}}."""
    out = {}
    with open(path, "rb") as f:
        magic, _, _ = pystruct.unpack("<4sII", f.read(12))
        if magic != b"glTF":
            return out
        clen, _ = pystruct.unpack("<II", f.read(8))
        doc = json.loads(f.read(clen).decode("utf-8"))
        bin_start = 20 + clen + 8
        views, images, textures = doc.get("bufferViews", []), doc.get("images", []), doc.get("textures", [])
        hashes = {}

        def image_hash(tex_ref):
            if not hash_images or not tex_ref or "index" not in tex_ref:
                return None
            src = textures[tex_ref["index"]].get("source")
            if src is None:
                return None
            if src not in hashes:
                view = views[images[src]["bufferView"]]
                f.seek(bin_start + view.get("byteOffset", 0))
                hashes[src] = hashlib.md5(f.read(view["byteLength"])).hexdigest()[:10]
            return hashes[src]

        for m in doc.get("materials", []):
            pbr = m.get("pbrMetallicRoughness", {})
            entry = {"tint": pbr.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0]), "rough": pbr.get("roughnessFactor", 1.0), "metal": pbr.get("metallicFactor", 1.0),
                     "emissive": m.get("emissiveFactor", [0.0, 0.0, 0.0]), "images": {}}
            for role, ref in (("BaseColor", pbr.get("baseColorTexture")), ("Normal", m.get("normalTexture")),
                              ("ORM", pbr.get("metallicRoughnessTexture") or m.get("occlusionTexture"))):
                h = image_hash(ref)
                if h:
                    entry["images"][role] = h
            entry["has_orm"] = bool(pbr.get("metallicRoughnessTexture") or m.get("occlusionTexture"))
            out[m.get("name", "")] = entry
    return out


def texture_params(material):
    """The textures a slot's current material carries, by role (an Interchange material, or one of our instances)."""
    found = {}
    if not isinstance(material, unreal.MaterialInstanceConstant):
        return found
    for name in MEL.get_texture_parameter_names(material):
        tex = MEL.get_material_instance_texture_parameter_value(material, name)
        low = str(name).lower()
        path = tex.get_path_name() if tex is not None else ""
        # Not the defaults of a master or of Interchange's own materials: only what the asset brought.
        if tex is None or low.startswith("wx") or "/Engine/" in path or "/Interchange" in path or "/Generated/Textures/World/" in path or "/Generated/Textures/Weather/" in path or "/Generated/Textures/Surface/" in path:
            continue
        if "basecolor" in low or "diffuse" in low:
            found["BaseColor"] = tex
        elif "normal" in low:
            found["Normal"] = tex
        elif "rough" in low or "metal" in low or "occlusion" in low or "orm" in low:
            found.setdefault("ORM", tex)
    return found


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


shared_cache = {}
stats = {"shared_new": 0, "shared_reused": 0, "dropped": 0}
library_index = {}


def surface_parameters(spec, rough_factor):
    """A sidecar's "surfaces" entry for a flat-coloured slot: a shared tiling texture set (C:\\ttd\\textures\\<library>\\<name>)
    read by TEXCOORD_0 in metres. Its normal map and roughness give the slot its micro surface; its albedo only modulates
    the slot's own colour. Returns (textures, scalars) or None when the library has no such texture."""
    lib, name = spec.get("library", "world"), spec.get("texture", "")
    root = os.path.join(TEXTURE_DIR, lib)
    if lib not in library_index:
        try:
            with open(os.path.join(root, "index.json"), encoding="utf-8") as f:
                library_index[lib] = {e["name"]: e for e in json.load(f)["textures"]}
        except Exception:
            library_index[lib] = {}
    entry = library_index[lib].get(name)
    if entry is None or not os.path.exists(os.path.join(root, name, "normal.png")):
        return None
    dest = f"{TEX}/Surface/{lib}"
    textures = {"BaseColor": import_texture(os.path.join(root, name, "albedo.png"), dest, f"T_{name}_D", "color"),
                # the libraries keep OpenGL normals (green up); a tangent-space normal map in Unreal has green down
                "Normal": import_texture(os.path.join(root, name, "normal.png"), dest, f"T_{name}_N", "normal", flip_green=True),
                "ORM": import_texture(os.path.join(root, name, "orm.png"), dest, f"T_{name}_ORM", "mask")}
    covers = spec.get("covers_m") or entry.get("covers_m") or [1.0, 1.0]
    lin = []
    for i in (1, 3, 5):
        c = int(str(entry.get("mean_colour", "#808080"))[i:i + 2], 16) / 255.0
        lin.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    spread = float(spec.get("roughness_spread", 1.0))
    scalars = {"UVScaleU": 1.0 / max(float(covers[0]), 0.01), "UVScaleV": 1.0 / max(float(covers[1]), 0.01),
               "NormalStrength": float(spec.get("normal_strength", 0.2)),
               "SurfaceMean": max(0.2126 * lin[0] + 0.7152 * lin[1] + 0.0722 * lin[2], 0.004), "SurfaceGain": float(spec.get("albedo_gain", 0.8)),
               # roughness = the slot's own, spread around it by the texture
               "RoughnessScale": spread, "RoughnessBias": rough_factor - spread * float(entry.get("roughness_mean", 0.5)),
               "OcclusionStrength": 0.0}
    return textures, scalars


def shared_texture(tex, slot, role, image_hash):
    """A texture that many .glb files embed is kept once. Returns (the texture to use, the duplicate to drop or None)."""
    if not image_hash:
        return tex, None
    name = f"T_{slot}_{role}_{image_hash[:8]}"
    final = f"{KIT}/{name}"
    kept = shared_cache.get(final) or load(final)
    if kept is not None:
        shared_cache[final] = kept
        stats["shared_reused"] += 1
        return kept, (tex if tex.get_path_name().split(".")[0] != final else None)
    C = unreal.TextureCompressionSettings
    if role == "Normal":
        tex.set_editor_property("compression_settings", C.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
    elif role == "ORM":
        tex.set_editor_property("compression_settings", C.TC_MASKS)
        tex.set_editor_property("srgb", False)
    src = tex.get_path_name().split(".")[0]
    kept = tex
    if EAL.rename_asset(src, final):
        kept = load(final) or tex
        EAL.save_loaded_asset(kept)
        stats["shared_new"] += 1
    shared_cache[final] = kept
    return kept, None


def assign_materials(mesh, asset_id, category, folder, sidecar, glb, mask_png, part_of, fresh):
    """One instance of a master per slot: the slot's textures and factors, and its weathering."""
    # Animated life (wb_life.py): every slot plays the asset's vertex animation textures.
    vat = sidecar.get("vat")
    vat_pos, vat_nrm = wb_life.import_vat(asset_id, os.path.dirname(glb), vat) if vat else (None, None)
    slots = mesh.get_editor_property("static_materials")
    low_id = asset_id.lower()
    in_file = read_glb_materials(glb, hash_images=fresh)
    mask_tex = None
    wmask = sidecar.get("wmask") or {}
    if mask_png and os.path.exists(mask_png):
        mask_tex = wb_weather.import_mask(mask_png, asset_id, category, int(wmask.get("size", 512)))
        uv = int(wmask.get("texcoord", wmask.get("uv_index", 1)))
        if uv != 1:
            log(f"IMPORT_NOTE {asset_id}: the mask is on UV channel {uv}; the masters read channel 1, so this asset goes without its mask")
            mask_tex = None
    a_scalars, a_vectors = wb_weather.asset_parameters(asset_id, category, sidecar, part_of)
    classes = {}
    drop = []
    for index, slot in enumerate(slots):
        slot_name = str(slot.get_editor_property("material_slot_name"))
        current = slot.get_editor_property("material_interface")
        # Interchange names the slot after the glTF material; fall back to the material's own name.
        name = slot_name if slot_name and slot_name != "None" else (current.get_name() if current else f"slot{index}")
        master_name, prefix = master_for(name)
        no_snow = master_name == "M_AssetNoSnow"
        if master_name in ("M_Asset", "M_AssetNoSnow") and asset_id.startswith("track_"):
            master_name = "M_AssetBend"        # the railway curves track parts in the vertex shader (custom data 2..6)
        if vat:
            master_name = "M_Life"             # custom data 2..6 are the clip rows here
        src = in_file.get(name) or in_file.get(name.replace("_", ".")) or {}
        textures = texture_params(current)
        if fresh:
            for role in list(textures):
                textures[role], dup = shared_texture(textures[role], name, role, (src.get("images") or {}).get(role))
                if dup is not None:
                    drop.append(dup)
        scalars, vectors = {}, {}
        if master_name == "M_AssetBend" and no_snow:
            scalars["SnowScale"] = 0.0         # the one bend master serves both prefixes (the running band is nosnow_)
        tint = src.get("tint", [1.0, 1.0, 1.0, 1.0])
        vectors["Tint"] = (tint[0], tint[1], tint[2], 1.0)
        # Paint schemes per instance (colour): the asset's paint era turns on the repaint of its paint-coded surfaces.
        paint_era = (sidecar.get("paint") or {}).get("era")
        if paint_era is not None and master_name in ("M_Asset", "M_AssetNoSnow", "M_AssetBend", "M_AssetFade"):
            scalars["PaintEra"] = float(paint_era)
        # glTF: the factors multiply the texture, or stand alone when there is none (the default ORM is white).
        scalars["RoughnessScale"] = float(src.get("rough", 1.0 if "ORM" in textures else 0.8))
        scalars["MetallicScale"] = float(src.get("metal", 1.0 if "ORM" in textures else 0.0))
        scalars["OcclusionStrength"] = 1.0 if "ORM" in textures else 0.0
        surface = (sidecar.get("surfaces") or {}).get(name)
        if surface and not textures and master_name in ("M_Asset", "M_AssetNoSnow", "M_AssetBend"):
            made = surface_parameters(surface, float(src.get("rough", 0.8)))
            if made:
                textures.update(made[0])
                scalars.update(made[1])
        if master_name == "M_Glass" and "rail_" in name:
            scalars["Glow"] = 1.2              # signal and lamp lenses: coloured glass, lit from behind
            scalars["Darkness"] = 0.25
        if master_name == "M_Foliage":
            evergreen = bool(sidecar.get("evergreen")) or any(w in low_id or w in name.lower() for w in EVERGREEN_WORDS)
            scalars["Evergreen"] = 1.0 if evergreen else 0.0
            scalars["CanBlossom"] = 1.0 if any(w in low_id or w in name.lower() for w in BLOSSOM_WORDS) else 0.0
        params = {k: textures[k] for k in ("BaseColor", "Normal", "ORM") if k in textures}
        if vat:
            params["VatPos"], params["VatNrm"] = vat_pos, vat_nrm
            vectors["VatSize"] = (float(vat["verts"]), float(vat["rows"]), 0.0, 0.0)
        if master_name in WEATHERED_MASTERS:
            cls, class_vectors = wb_weather.class_parameters(name, category)
            traffic = sidecar.get("traffic")
            if cls and traffic is not None and "WxK6" in class_vectors:
                # Track: the oil and ash down the four-foot is as strong as the traffic over this piece
                # (the sidecar's suggestion: 1 plain line, 1.6 platform roads, 0.3 a siding).
                oil, stripe, railrust, verge = class_vectors["WxK6"]
                class_vectors["WxK6"] = (oil, stripe * float(traffic), railrust, verge)
            vectors.update(class_vectors)
            if cls:
                classes[name] = cls
                scalars.update(a_scalars)
                vectors.update(a_vectors)
                if mask_tex is not None:
                    params["WxMask"] = mask_tex
        mi = make_instance(unreal.load_asset(f"{MAT}/{master_name}"), folder, f"MI_{asset_id}_{name}", scalars=scalars, vectors=vectors, textures=params)
        mesh.set_material(index, mi)
    return classes, drop


def clean_folder(folder, asset_id, drop):
    """After a fresh import: Interchange's own material instances and the textures a kit already has are not needed."""
    keep_prefix = (f"SM_{asset_id}", f"MI_{asset_id}_")
    for path in EAL.list_assets(folder, recursive=True, include_folder=False):
        obj_path = str(path).split(".")[0]
        name = obj_path.rsplit("/", 1)[-1]
        if name.startswith(keep_prefix):
            continue
        data = EAL.find_asset_data(obj_path)
        cls = str(data.asset_class_path.asset_name) if data else ""
        if cls in ("MaterialInstanceConstant", "Material"):
            try:
                EAL.delete_asset(obj_path)
            except Exception:
                pass
    for tex in drop:
        try:
            if EAL.delete_asset(tex.get_path_name().split(".")[0]):
                stats["dropped"] += 1
        except Exception:
            pass


def import_lods(asset_id, mesh, glb, vat):
    """A figure's lower levels of detail (sidecar vat.lods: <id>_lod1.glb, _lod2.glb with their screen sizes) as LOD1,
    LOD2 of the same mesh: LOD0's materials by slot, full-precision UVs (the vat column), no lightmap UVs. If Unreal
    will not take one, the figure keeps what it has (LOD0) and the log says so."""
    lods = vat.get("lods") or []
    done = 0
    for i, lod in enumerate(lods, start=1):
        path = os.path.join(os.path.dirname(glb), lod.get("mesh", ""))
        if not os.path.exists(path):
            log(f"IMPORT_NOTE {asset_id}: LOD{i} file missing ({lod.get('mesh')}); LOD0 only from here")
            break
        try:
            got = SMES.import_lod(mesh, i, path)
        except Exception:  # noqa: BLE001
            got = -1
        if got != i:
            # Unreal 5.8's import_lod takes no .glb: import the file as a mesh of its own in a scratch folder and copy
            # its LOD0 in as LOD i (by slot name, so LOD0's materials stay)
            tmp = f"{GEN}/_lodtmp/{asset_id}_lod{i}"
            try:
                if EAL.does_directory_exist(tmp):
                    EAL.delete_directory(tmp)
                made = import_file(path, tmp) or []
                src = [a for a in made if isinstance(a, unreal.StaticMesh)]
                if not src:
                    log(f"IMPORT_NOTE {asset_id}: LOD{i}: the scratch import made no mesh ({[type(a).__name__ for a in made]})")
                got = SMES.set_lod_from_static_mesh(mesh, i, src[0], 0, True) if src else -1
                if src and got != i:
                    log(f"IMPORT_NOTE {asset_id}: LOD{i}: set_lod_from_static_mesh -> {got} (source {src[0].get_name()}: "
                        f"{src[0].get_num_lods()} LODs, {src[0].get_num_triangles(0)} tris; target has {mesh.get_num_lods()} LODs)")
            except Exception as e:  # noqa: BLE001
                log(f"IMPORT_NOTE {asset_id}: LOD{i} not imported ({e})")
                got = -1
            finally:
                if EAL.does_directory_exist(tmp):
                    EAL.delete_directory(tmp)
        if got != i:
            log(f"IMPORT_NOTE {asset_id}: LOD{i} not imported (returned {got})")
            break
        build = SMES.get_lod_build_settings(mesh, i)
        build.set_editor_property("generate_lightmap_u_vs", False)
        build.set_editor_property("use_full_precision_u_vs", True)
        SMES.set_lod_build_settings(mesh, i, build)
        done = i
    if done:
        sizes = [1.0] + [float(l.get("screen_size", 0.0)) for l in lods[:done]]
        try:
            mesh.set_editor_property("auto_compute_lod_screen_size", False)
            SMES.set_lod_screen_sizes(mesh, sizes) if hasattr(SMES, "set_lod_screen_sizes") else None
        except Exception as e:  # noqa: BLE001
            log(f"IMPORT_NOTE {asset_id}: LOD screen sizes left automatic ({e})")
        log(f"IMPORT_LODS {asset_id}: {done + 1} levels, screen sizes {sizes}, tris {[mesh.get_num_triangles(k) for k in range(done + 1)]}")


def import_mesh(category, asset_id, glb, folder, mesh_path, has_mask, sidecar=None):
    if EAL.does_directory_exist(folder):
        EAL.delete_directory(folder)
    assets = import_file(glb, folder)
    meshes = [a for a in assets if isinstance(a, unreal.StaticMesh)]
    if not meshes:
        log(f"IMPORT_FAIL {asset_id}: no static mesh in {glb} ({len(assets)} objects)")
        return None
    if len(meshes) > 1:
        log(f"IMPORT_NOTE {asset_id}: {len(meshes)} meshes in the file; using the largest (the contract says one mesh per file)")
        meshes.sort(key=lambda m: -m.get_num_triangles(0))
    mesh = meshes[0]
    if mesh.get_path_name().split(".")[0] != mesh_path:
        EAL.rename_asset(mesh.get_path_name().split(".")[0], mesh_path)
        mesh = unreal.load_asset(mesh_path)
    # The mask lives on UV channel 1. Interchange's default build generates lightmap UVs into exactly that channel
    # (source 0, destination 1) and so writes over it: the mesh keeps the mask's layout in its source data, but what is
    # drawn has the generated one. Nothing here is lit by lightmaps, so the generation is switched off and the mesh
    # built again. (The one way found to avoid the second build is an Interchange pipeline override; its default glTF
    # pipeline assets are not where the documentation puts them in 5.8.)
    vat = (sidecar or {}).get("vat")
    if has_mask or vat:
        build = SMES.get_lod_build_settings(mesh, 0)
        # The vat layer is UV channel 1 too, and its u must come through exactly: one texel is one vertex, and a
        # half-float u cannot tell 4096 columns apart.
        if build.get_editor_property("generate_lightmap_u_vs") or (vat and not build.get_editor_property("use_full_precision_u_vs")):
            build.set_editor_property("generate_lightmap_u_vs", False)
            if vat:
                build.set_editor_property("use_full_precision_u_vs", True)
            SMES.set_lod_build_settings(mesh, 0, build)
    settings = mesh.get_editor_property("nanite_settings")
    if vat:
        # Animated life is drawn without Nanite: Nanite simplifies a mesh into new vertices whose u no longer names a
        # column of the textures, so a figure would fall apart as it gets small on screen. The figures are 3,000
        # triangles; plain instancing draws thousands.
        if settings.get_editor_property("enabled"):
            settings.set_editor_property("enabled", False)
            mesh.set_editor_property("nanite_settings", settings)
        wb_life.extend_bounds(mesh, sidecar, vat)
        import_lods(asset_id, mesh, glb, vat)
        return mesh
    # Nanite. Interchange turns it on at import; only touch the mesh (and rebuild it) if it did not.
    if not settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", True)
        mesh.set_editor_property("nanite_settings", settings)
    # >>> integration (the vegetation artist's first request, docs/art/review/flora/README.md): leaves, blossom and
    # ground cover are many small separate triangles. Nanite drops those as a mesh gets small on screen, so a crown
    # thins to bare wood at the distance the game is played from; Preserve Area enlarges what is left to keep the
    # coverage. For every mesh with a foliage_ slot (foliage_setup.py does the same for meshes already imported).
    slots = [str(m.get_editor_property("material_slot_name")).lower() for m in mesh.get_editor_property("static_materials")]
    # (Unreal 5.8 names it shape_preservation; the older preserve_area property is gone from Python.)
    keep_area = unreal.NaniteShapePreservation.PRESERVE_AREA
    # Only for plants (category nature): on a building with a few merged flower patches it enlarged the big flat roofs
    # as the mesh got small on screen, as white sheets over the streets (v0.5b, office_1970_a; art-town's diagnosis).
    if category == "nature" and any(n.startswith("foliage_") for n in slots) and settings.get_editor_property("shape_preservation") != keep_area:
        settings.set_editor_property("shape_preservation", keep_area)
        mesh.set_editor_property("nanite_settings", settings)   # setting the property rebuilds the mesh
    # <<< integration
    return mesh


def collect_parts(sidecars):
    """{part mesh id: (kind, height of its origin above the parent's origin, radius)} from every sidecar's parts."""
    out = {}

    def walk(parts, z0):
        for p in parts or []:
            at = p.get("at") or [0, 0, 0]
            z = z0 + float(at[2])
            if p.get("mesh") and p.get("kind") not in ("foliage", "blossom"):
                out.setdefault(p["mesh"], (p.get("kind", ""), z, float(p.get("radius") or 0.0)))
            walk(p.get("parts"), z)

    for side in sidecars.values():
        walk(side.get("parts"), 0.0)
    return out


def main():
    args = []
    for a in sys.argv[1:]:
        if a.startswith("@") and os.path.exists(a[1:]):      # @file: ids or prefixes, one per line (long batches)
            with open(a[1:], encoding="utf-8") as f:
                args += [x.strip() for x in f if x.strip()]
        elif not a.startswith("--"):
            args.append(a)
    force = "--force" in sys.argv
    rematerial = "--rematerial" in sys.argv
    t0 = time.time()
    manifest, state = {}, {}
    for path, target in ((MANIFEST, "manifest"), (STATE, "state")):
        if os.path.exists(path):
            try:
                with open(path, encoding="utf-8") as f:
                    data = json.load(f)
                if target == "manifest":
                    manifest = data.get("assets", {})
                else:
                    state = data
            except Exception:
                pass
    os.makedirs(os.path.dirname(MANIFEST), exist_ok=True)
    rev = material_rev()

    # Everything there is, and every sidecar (a part's ground height comes from its parent's sidecar).
    todo, sidecars = [], {}
    for root in [EXPORT_DIR] + EXTRA_EXPORT:
        for category in sorted(os.listdir(root)):
            cat_dir = os.path.join(root, category)
            if not os.path.isdir(cat_dir):
                continue
            for f in sorted(os.listdir(cat_dir)):
                if f.endswith(".glb"):
                    asset_id = f[:-4]
                    glb, side_path, origin = pick_source(category, asset_id, root)
                    sidecars[asset_id] = read_sidecar(side_path)
                    todo.append((category, asset_id, glb, side_path, origin))
    parts = collect_parts(sidecars)
    # a figure's lower levels of detail are files of their own (<id>_lod1.glb) but parts of its mesh, never assets
    lod_files = {l.get("mesh", "")[:-4] for side in sidecars.values() for l in ((side.get("vat") or {}).get("lods") or [])}
    # and a figure's one-file LOD set (<id>_lodset.glb, art-people's 15 November test): Interchange keeps its three meshes
    # apart, so it is never an asset either
    lod_files |= {t[1] for t in todo if t[1].endswith("_lodset")} | {a for a in manifest if a.endswith("_lodset")}
    todo = [t for t in todo if t[1] not in lod_files]
    for lod_id in sorted(lod_files & set(manifest)):      # imported as assets of their own before 15 November
        cat = manifest[lod_id].get("category", "life")
        folder = f"{ASSETS}/{cat}/{lod_id}"
        if EAL.does_directory_exist(folder):
            EAL.delete_directory(folder)
        del manifest[lod_id]
        state.pop(lod_id, None)
        log(f"IMPORT_NOTE {lod_id}: a level of detail, not an asset: removed")

    def save():
        with open(MANIFEST, "w", encoding="utf-8") as f:
            json.dump({"assets": manifest}, f, indent=1)
        with open(STATE, "w", encoding="utf-8") as f:
            json.dump(state, f, indent=1)

    done = rebuilt = skipped = failed = 0
    mappings, class_count = {}, {}
    for category, asset_id, glb, side_path, origin in todo:
        if args and not any(asset_id.startswith(a) or a == category + "/" for a in args):
            continue
        sidecar = sidecars[asset_id]
        wmask = sidecar.get("wmask") or {}
        mask_png = os.path.join(os.path.dirname(glb), wmask["file"]) if wmask.get("file") else None
        folder = f"{ASSETS}/{category}/{asset_id}"
        mesh_path = f"{folder}/SM_{asset_id}"
        want = {"src": glb, "glb": file_sig(glb), "side": file_sig(side_path), "mask": file_sig(mask_png), "mat": rev, "imp": IMPORT_REV}
        if sidecar.get("vat"):
            want["vat"] = [file_sig(os.path.join(os.path.dirname(glb), sidecar["vat"].get(k, ""))) for k in ("pos", "nrm")] + [wb_life.REV]
        have = state.get(asset_id) or {}
        exists = EAL.does_asset_exist(mesh_path)
        mesh_ok = exists and not force and have.get("src") == glb and have.get("glb") == want["glb"] and have.get("imp") == IMPORT_REV
        if exists and not force and not have:
            # Imported before this script kept its state file: trust the stamp on the mesh when the source is the same file.
            mesh = load(mesh_path)
            mesh_ok = origin == "original" and not mask_png and EAL.get_metadata_tag(mesh, "wb_src_mtime") == str(want["glb"][0])
        # What the game reads about an asset's weathering (WbWeather.cpp): its own age and whether it chains.
        wx_scalars, _ = wb_weather.asset_parameters(asset_id, category, sidecar, parts.get(asset_id))
        wx = {"age": wx_scalars["WxAge"], "world": wx_scalars["WxWorld"] > 0.5}
        if mesh_ok and have == want and not rematerial and asset_id in manifest:
            manifest[asset_id].setdefault("sidecar", {})["wx"] = wx
            skipped += 1
            continue
        try:
            fresh = not mesh_ok
            mesh = import_mesh(category, asset_id, glb, folder, mesh_path, bool(mask_png), sidecar) if fresh else load(mesh_path)
            if mesh is None:
                failed += 1
                continue
            classes, drop = assign_materials(mesh, asset_id, category, folder, sidecar, glb, mask_png, parts.get(asset_id), fresh)
            EAL.set_metadata_tag(mesh, "wb_src_mtime", str(want["glb"][0]))
            if fresh:
                EAL.save_directory(folder, only_if_is_dirty=False, recursive=True)
                clean_folder(folder, asset_id, drop)
            else:
                EAL.save_directory(folder, only_if_is_dirty=True, recursive=True)
        except Exception as e:  # keep going: one bad export must not block the rest
            log(f"IMPORT_FAIL {asset_id}: {e}")
            failed += 1
            continue
        entry = {"mesh": mesh.get_path_name(), "category": category, "sidecar": dict(sidecar, wx=wx), "source": origin,
                 "weather": {"mask": bool(mask_png), "classes": classes}}
        # (An animated mesh's bounds are those of all its clips, not of the rest pose.)
        axes = axis_mapping({"bounds": sidecar["vat"].get("bounds")} if sidecar.get("vat") else sidecar, mesh)
        if axes:
            entry["axes"] = axes
            mappings[axes["mapping"]] = mappings.get(axes["mapping"], 0) + 1
        manifest[asset_id] = entry
        state[asset_id] = want
        for c in classes.values():
            class_count[c] = class_count.get(c, 0) + 1
        if fresh:
            done += 1
            slots = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
            log(f"imported {category}/{asset_id} ({origin}): {mesh.get_num_triangles(0)} tris, mask {'yes' if mask_png else 'no'}, "
                f"slots {slots}, axes {axes['mapping'] if axes else '?'} (error {axes['error_cm'] if axes else '?'} cm), {time.time() - t0:.0f} s")
        else:
            rebuilt += 1
        if (done + rebuilt) % 8 == 0:      # a long import that is interrupted keeps what it did
            save()
    # Assets that are gone from the export folders stay in the content, but not in the manifest.
    known = {t[1] for t in todo}
    for gone in [k for k in manifest if k not in known]:
        log(f"IMPORT_NOTE {gone}: no longer exported; dropped from the manifest")
        manifest.pop(gone)
        state.pop(gone, None)
    save()
    log(f"axis mappings seen: {mappings}")
    log(f"weathering classes assigned: {dict(sorted(class_count.items()))}")
    log(f"shared textures: {stats['shared_new']} new, {stats['shared_reused']} reused, {stats['dropped']} duplicates dropped")
    log(f"IMPORT_ASSETS_OK imported {done}, new materials only {rebuilt}, unchanged {skipped}, failed {failed}, manifest {len(manifest)} assets, {time.time() - t0:.0f} s")


main()
