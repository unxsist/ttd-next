"""The small life (helper life-2, day run 2026-11-22): the walking material and the meshes of art/blender/tiles/life.py.

  tools/buildpc/tiles-ue.sh art/unreal/life_assets.py [--export=C:/ttd/export-life-2] [--masters]   (TILES_PROJECT: which project)

1. M_TileLife (/Game/Tiles/Materials), built when missing or with --masters: colour from the vertex colour; masked,
   dithered out by per-instance custom data 3 (the game fades each one in and out); World Position Offset swings the
   parts about their joints (part in UV0.x, see life.py):
     custom data 0  the gait's phase in cycles (the game advances it with the distance walked, so feet do not slide)
     custom data 1  how much it walks (0 standing: a slow sway instead; 1 walking)
     custom data 2  the wheels' angle (radians) or how far a grazing head is down (0..1)
     custom data 3  fade 0..1
   The joints are scalar parameters, one instance per rig: MI_lf_human, MI_lf_cart, MI_lf_rider, MI_lf_cow,
   MI_lf_sheep (values from lf_rigs.json beside the meshes).
2. Every lf_*.glb as a plain (non-Nanite: World Position Offset on small meshes) static mesh /Game/Tiles/Life/SM_<id>.
Prints TILES_IMPORT_OK at the end.
"""
import json
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from ue_lib import EAL, MEL, Graph, get_or_create, import_file, load, log  # noqa: E402

ROOT = "/Game/Tiles"
MATS = f"{ROOT}/Materials"
MP = unreal.MaterialProperty
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
PARAMS = ["FrontX", "BackX", "TopZ", "KneeZ", "ShoulderZ", "ElbowZ", "NeckX", "NeckZ", "WheelX", "WheelZ", "LegSwing", "ArmSwing", "KneeBend", "Bob",
          "Kind", "HeadNod", "Graze"]


def rot(px, pz, a):
    return (f"{{ float c_ = cos({a}); float s_ = sin({a}); float dx_ = q.x - ({px}); float dz_ = q.z - ({pz});"
            f" q.x = ({px}) + dx_ * c_ - dz_ * s_; q.z = ({pz}) + dx_ * s_ + dz_ * c_; }}\n")


CODE = (
    "float part = floor(U + 0.001); float ph = D0 * 6.2831853; float amt = saturate(D1); float ex = D2; float dr = 0.01745329;\n"
    "float3 q = P;\n"
    "if (Kind < 0.5) {\n"
    "  if (part > 0.5 && part < 2.5) {\n"
    "    float off = part < 1.5 ? 0.0 : 3.14159265;\n"
    "    float a = amt * LegSwing * dr * sin(ph + off);\n"
    "    float cb = max(0.0, cos(ph + off)); float bend = amt * KneeBend * dr * cb * sqrt(cb);\n"
    "    float w = saturate((KneeZ + 4.0 - q.z) / 8.0);\n"
    + rot("0.0", "KneeZ", "-bend * w") + rot("0.0", "TopZ", "a") +
    "  } else if (part > 2.5 && part < 4.5) {\n"
    "    float off = part < 3.5 ? 3.14159265 : 0.0;\n"
    "    float a = amt * ArmSwing * dr * sin(ph + off);\n"
    "    float w = saturate((ElbowZ + 4.0 - q.z) / 8.0);\n"
    + rot("0.0", "ElbowZ", "(amt * 8.0 * dr + 0.5 * max(0.0, a)) * w") + rot("0.0", "ShoulderZ", "a") +
    "  } else if (part > 4.5 && part < 5.5) {\n"
    "    q.x += amt * 3.0 * sin(2.0 * ph) * saturate((TopZ + 10.0 - q.z) / (TopZ + 10.0));\n"
    "  }\n"
    "  q.y += (1.0 - amt) * 1.2 * sin(ph) * saturate(q.z / 170.0);\n"
    "  q.z += amt * Bob * cos(2.0 * ph);\n"
    "} else {\n"
    "  if (part > 0.5 && part < 4.5) {\n"
    "    float off = part < 1.5 ? 1.5707963 : (part < 2.5 ? 4.712389 : (part < 3.5 ? 0.0 : 3.14159265));\n"
    "    float px = part < 2.5 ? FrontX : BackX;\n"
    "    float a = amt * LegSwing * dr * sin(ph + off);\n"
    "    float cb = max(0.0, cos(ph + off)); float bend = amt * KneeBend * dr * cb * sqrt(cb);\n"
    "    float w = saturate((KneeZ + 4.0 - q.z) / 8.0);\n"
    + rot("px", "KneeZ", "-bend * w") + rot("px", "TopZ", "a") +
    "  } else if (part > 5.5 && part < 6.5) {\n"
    "    float gz = abs(Graze) > 0.5 ? saturate(ex) : 0.0;\n"
    "    float a = dr * (HeadNod * amt * sin(2.0 * ph) + Graze * gz + 2.5 * gz * sin(ph * 9.0));\n"
    + rot("NeckX", "NeckZ", "a") +
    "  } else if (part > 6.5) {\n"
    + rot("WheelX", "WheelZ", "-ex") +
    "  }\n"
    "  q.z += amt * Bob * cos(4.0 * ph);\n"
    "}\n"
    "return q - P;\n")


def build_master():
    g = Graph(MATS, "M_TileLife")
    m = g.mat
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    d = [g.node(unreal.MaterialExpressionPerInstanceCustomData, data_index=i, const_default_value=(1.0 if i == 3 else 0.0)) for i in range(4)]
    pos = g.node(unreal.MaterialExpressionPreSkinnedPosition)
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)
    mask = g.node(unreal.MaterialExpressionComponentMask, r=True, g=False, b=False, a=False)
    g.link(uv, "", mask, "")
    inputs = [("P", pos), ("U", mask), ("D0", d[0]), ("D1", d[1]), ("D2", d[2])]
    defaults = {"TopZ": 88.0, "KneeZ": 48.0, "ShoulderZ": 141.0, "ElbowZ": 112.0, "LegSwing": 26.0, "ArmSwing": 20.0, "KneeBend": 38.0, "Bob": 1.6}
    for p in PARAMS:
        inputs.append((p, g.scalar(p, defaults.get(p, 0.0))))
    delta = g.custom(CODE, inputs, output_type=F3, description="LifeMotion")
    xf = g.node(unreal.MaterialExpressionTransform, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(delta, "", xf, "")
    g.out(xf, "", MP.MP_WORLD_POSITION_OFFSET)
    vc = g.node(unreal.MaterialExpressionVertexColor)
    base = g.custom("return Tint.rgb * pow(max(V.rgb, 0.0001), VcPow);", [("V", vc), ("Tint", g.vector("Tint", (1.0, 1.0, 1.0))), ("VcPow", g.scalar("VcPow", 1.0))],
                    description="Base")
    g.out(base, "", MP.MP_BASE_COLOR)
    g.out(g.scalar("Roughness", 0.85), "", MP.MP_ROUGHNESS)
    g.out(g.scalar("Specular", 0.3), "", MP.MP_SPECULAR)
    fade = g.custom("return saturate(A);", [("A", d[3])], output_type=F1, description="Fade")
    fn = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA")
    dither = g.node(unreal.MaterialExpressionMaterialFunctionCall)
    dither.set_material_function(fn)
    ok = any(MEL.connect_material_expressions(fade, "", dither, name) for name in ("Alpha Threshold", "AlphaThreshold", "Alpha"))
    log(f"life dither linked: {ok}")
    g.out(dither, "", MP.MP_OPACITY_MASK)
    m.set_editor_property("used_with_instanced_static_meshes", True)
    m.set_editor_property("used_with_nanite", False)
    return g.finish()


def rig_instance(slot, rig):
    mi, _ = get_or_create(f"MI_{slot}", MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", load(f"{MATS}/M_TileLife"))
    for k in PARAMS:
        MEL.set_material_instance_scalar_parameter_value(mi, k, float(rig.get(k, 0.0)))
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi


def import_mesh(asset_id, glb, mi):
    tmp = f"{ROOT}/_import/{asset_id}"
    if EAL.does_directory_exist(tmp):
        EAL.delete_directory(tmp)
    meshes = [a for a in import_file(glb, tmp) if isinstance(a, unreal.StaticMesh)]
    if not meshes:
        log(f"TILES_IMPORT_FAIL {asset_id}: no static mesh in {glb}")
        return None
    mesh = max(meshes, key=lambda x: x.get_num_triangles(0))
    dest = f"{ROOT}/Life/SM_{asset_id}"
    if EAL.does_asset_exist(dest):
        EAL.delete_asset(dest)
    EAL.rename_asset(mesh.get_path_name().split(".")[0], dest)
    mesh = unreal.load_asset(dest)
    settings = mesh.get_editor_property("nanite_settings")
    if settings.get_editor_property("enabled"):
        settings.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", settings)
    for i in range(len(mesh.get_editor_property("static_materials"))):
        mesh.set_material(i, mi)
    EAL.delete_directory(tmp)
    EAL.save_loaded_asset(mesh)
    uvs = unreal.EditorStaticMeshLibrary.get_num_uv_channels(mesh, 0)
    b = mesh.get_bounding_box()
    log(f"TILES_IMPORTED {asset_id} -> {dest} tris {mesh.get_num_triangles(0)} uv channels {uvs} bounds {b.min} {b.max}")
    return mesh


def main(args):
    export = os.environ.get("TTD_EXPORT", r"C:\ttd\export")
    for a in args:
        if a.startswith("--export="):
            export = a.split("=", 1)[1]
    src = os.path.join(export, "tiles")
    with open(os.path.join(src, "lf_rigs.json"), encoding="utf-8") as f:
        rigs = json.load(f)
    for d in (ROOT, MATS, f"{ROOT}/Life"):
        if not EAL.does_directory_exist(d):
            EAL.make_directory(d)
    if "--masters" in args or not EAL.does_asset_exist(f"{MATS}/M_TileLife"):
        build_master()
        log("built M_TileLife")
    mis = {slot: rig_instance(slot, rig) for slot, rig in rigs.items()}
    count = 0
    for fn in sorted(os.listdir(src)):
        if not (fn.startswith("lf_") and fn.endswith(".glb")):
            continue
        aid = fn[:-4]
        with open(os.path.join(src, aid + ".json"), encoding="utf-8") as f:
            rig = json.load(f).get("rig", "lf_human")
        if import_mesh(aid, os.path.join(src, fn), mis[rig]):
            count += 1
    log(f"TILES_IMPORT_OK {count} meshes")


main(sys.argv[1:])
