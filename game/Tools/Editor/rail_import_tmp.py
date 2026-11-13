"""TEMPORARY: imports the railway's meshes until the real asset import (first engineer) lands.

Reads C:\\ttd\\export\\{rolling,track}\\*.glb, the prop_rail_* props and the railway buildings,
makes Nanite static meshes at /Game/Generated/Rail/<asset id>, and gives every material slot an
instance of the rail masters (rail_materials.py) with the textures and factors the glTF carried.
Delete this file when the real import does the same with the game's master materials; the
renderer only needs the meshes to be findable by asset id (WbRailAssets.cpp, FindMesh).

Arguments: optional name prefixes (import only assets whose id starts with one of them).
"""
import hashlib
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import EAL, EXPORT_DIR, GEN, MEL, import_file, load, log, make_instance  # noqa: E402
import rail_materials  # noqa: E402

RAIL = f"{GEN}/Rail"
MAT = rail_materials.MAT
STAGING = "/Game/RailStaging"
VERSION = "5"   # bump to import every mesh again
BUILDINGS = ("platform_", "viaduct_", "tunnel_portal_a", "footbridge_a", "retaining_wall_8m", "signal_box_a", "water_tower_a", "station_building_a", "goods_shed_a", "coal_stage_a")
PUFFS = os.path.join(os.path.dirname(__file__), "..", "..", "..", "art", "2d", "railfx", "steam_puffs.png")


def wanted():
    out = []
    for cat in ("rolling", "track", "prop", "building"):
        d = os.path.join(EXPORT_DIR, cat)
        if not os.path.isdir(d):
            continue
        for f in sorted(os.listdir(d)):
            if not f.endswith(".glb"):
                continue
            name = f[:-4]
            if cat == "prop" and not name.startswith("prop_rail_"):
                continue
            if cat == "building" and not name.startswith(BUILDINGS):
                continue
            out.append((cat, name, os.path.join(d, f)))
    return out


def texture_kind(param):
    p = param.lower()
    if "normal" in p:
        return "Normal"
    if "basecolor" in p or "base_color" in p or "diffuse" in p or "albedo" in p:
        return "BaseColor"
    if "metal" in p or "rough" in p or "occlusion" in p or "orm" in p:
        return "ORM"
    return None


shared_textures = {}
instances = {}
first_dump = [True]


def shared_texture(tex, kind):
    """Every .glb embeds its own copy of the kit's texture sets. The first copy of each is moved to
    /Game/Generated/Rail/Tex and saved; later copies are dropped in favour of it."""
    key = str(tex.get_name())
    if key in shared_textures:
        return shared_textures[key]
    final = f"{RAIL}/Tex/{key}"
    kept = load(final)
    if kept is None:
        C = unreal.TextureCompressionSettings
        want = {"Normal": C.TC_NORMALMAP, "ORM": C.TC_MASKS}.get(kind)
        if want is not None:
            tex.set_editor_property("compression_settings", want)
            tex.set_editor_property("srgb", False)
        src = tex.get_path_name().split(".")[0]
        if EAL.rename_asset(src, final):
            kept = load(final)
        if kept is None:
            kept = tex
        EAL.save_loaded_asset(kept)
    shared_textures[key] = kept
    return kept


def slot_material(asset_id, slot, src, sidecar):
    """Makes (or reuses) the rail material instance for one slot from what the glTF material carried."""
    textures, tint, rough, metal = {}, None, None, None
    if isinstance(src, unreal.MaterialInstanceConstant):
        if first_dump[0]:
            first_dump[0] = False
            log(f"glTF material parameters of {asset_id}/{slot}: textures {[str(n) for n in MEL.get_texture_parameter_names(src)]} scalars {[str(n) for n in MEL.get_scalar_parameter_names(src)]} vectors {[str(n) for n in MEL.get_vector_parameter_names(src)]} parent {src.get_editor_property('parent').get_path_name()}")
        for n in MEL.get_texture_parameter_names(src):
            kind = texture_kind(str(n))
            tex = MEL.get_material_instance_texture_parameter_value(src, n)
            if kind and tex is not None and not tex.get_path_name().startswith("/Engine") and not tex.get_path_name().startswith("/Interchange"):
                textures.setdefault(kind, shared_texture(tex, kind))
        for n in MEL.get_vector_parameter_names(src):
            if "basecolor" in str(n).lower() and "factor" in str(n).lower():
                c = MEL.get_material_instance_vector_parameter_value(src, n)
                tint = (c.r, c.g, c.b)
        for n in MEL.get_scalar_parameter_names(src):
            low = str(n).lower()
            if "roughnessfactor" in low:
                rough = MEL.get_material_instance_scalar_parameter_value(src, n)
            elif "metallicfactor" in low:
                metal = MEL.get_material_instance_scalar_parameter_value(src, n)
    params = (sidecar.get("material_params") or {}).get(slot)
    if params and "BaseColor" not in textures:
        tint = tuple(params["base_color_linear"])
        rough = params["roughness"]
        metal = params["metallic"]
    tint = tint or (1.0, 1.0, 1.0)
    bend = asset_id.startswith("track_")
    if slot.startswith("glass_"):
        master, scalars = "M_WbRailGlass", {"Glow": 0.35 if "rail_" in slot else 0.0, "Darkness": 0.25 if "rail_" in slot else 0.75}
    else:
        master = "M_WbRailBend" if bend else "M_WbRail"
        scalars = {"Emissive": 8.0 if slot.startswith("emit_") else 0.0}
        if "ORM" in textures:
            scalars.update(RoughnessScale=1.0 if rough is None else rough, RoughnessBias=0.0, MetallicScale=1.0 if metal is None else metal, OcclusionStrength=1.0)
        else:
            scalars.update(RoughnessScale=0.0, RoughnessBias=0.5 if rough is None else rough, MetallicScale=0.0 if metal is None else metal, OcclusionStrength=0.0)
    key = (master, tuple(sorted((k, t.get_path_name()) for k, t in textures.items())), tuple(round(v, 4) for v in tint), tuple(sorted(scalars.items())))
    if key not in instances:
        name = f"MI_{master[5:]}_{slot}_{hashlib.md5(repr(key).encode()).hexdigest()[:6]}"
        instances[key] = make_instance(load(f"{MAT}/{master}"), MAT, name, scalars=scalars, vectors={"Tint": tint}, textures=textures if master != "M_WbRailGlass" else None)
    return instances[key]


def import_one(cat, asset_id, glb):
    sidecar = {}
    side = glb[:-4] + ".json"
    if os.path.isfile(side):
        with open(side, "r", encoding="utf-8") as f:
            sidecar = json.load(f)
    final = f"{RAIL}/{asset_id}"
    stamp = str(int(os.path.getmtime(glb)))
    existing = load(final)
    if existing is not None and EAL.get_metadata_tag(existing, "wb_src_mtime") == stamp and EAL.get_metadata_tag(existing, "wb_rail_import") == VERSION:
        return existing, False
    assets = import_file(glb, f"{STAGING}/{asset_id}")
    mesh = next((a for a in assets if isinstance(a, unreal.StaticMesh)), None)
    if mesh is None:
        log(f"NO STATIC MESH in {glb}: {[a.get_path_name() for a in assets]}")
        return None, False
    slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
    sources = [m.get_editor_property("material_interface") for m in mesh.get_editor_property("static_materials")]
    for i, (slot, src) in enumerate(zip(slots, sources)):
        mesh.set_material(i, slot_material(asset_id, slot, src, sidecar))
    settings = mesh.get_editor_property("nanite_settings")
    settings.set_editor_property("enabled", True)
    mesh.set_editor_property("nanite_settings", settings)
    b = mesh.get_bounding_box()
    EAL.save_loaded_asset(mesh)
    if mesh.get_path_name().split(".")[0] != final:
        if EAL.does_asset_exist(final):
            EAL.delete_asset(final)
        if not EAL.rename_asset(mesh.get_path_name().split(".")[0], final):
            log(f"RENAME FAILED {mesh.get_path_name()} -> {final}")
    done = load(final)
    if done is not None:
        # The stamps go on the asset where it ends up: metadata lives in the package and does not follow a rename.
        EAL.set_metadata_tag(done, "wb_src_mtime", stamp)
        EAL.set_metadata_tag(done, "wb_rail_import", VERSION)
        EAL.save_loaded_asset(done)
    log(f"rail mesh {asset_id}: slots {slots} bounds cm ({b.min.x:.0f}, {b.min.y:.0f}, {b.min.z:.0f}) .. ({b.max.x:.0f}, {b.max.y:.0f}, {b.max.z:.0f})")
    return done, True


def import_puffs():
    if not os.path.isfile(PUFFS):
        log(f"no steam puff atlas at {PUFFS}")
        return None
    from content_lib import import_texture
    tex = import_texture(os.path.abspath(PUFFS), f"{RAIL}/Tex", "T_WbSteamPuffs", "gray")
    return tex


def main():
    prefixes = tuple(a for a in sys.argv[1:] if not a.startswith("-"))
    rail_materials.build_all(import_puffs())
    count = fresh = 0
    for cat, asset_id, glb in wanted():
        if prefixes and not asset_id.startswith(prefixes):
            continue
        try:
            mesh, new = import_one(cat, asset_id, glb)
        except Exception as e:  # keep going: one bad file must not stop the rest
            log(f"IMPORT FAILED {asset_id}: {e}")
            continue
        count += 1 if mesh is not None else 0
        fresh += 1 if new else 0
    EAL.save_directory(MAT, only_if_is_dirty=True, recursive=True)
    EAL.save_directory(RAIL, only_if_is_dirty=True, recursive=True)
    log(f"rail import: {count} meshes ({fresh} imported now), {len(instances)} material instances, {len(shared_textures)} shared textures")
    log("RAIL_IMPORT_OK")


main()
