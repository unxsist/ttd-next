"""Animated life: the engine half of docs/art/asset-contract.md, "Animated life (vertex animation)".

  M_Life        the master for every figure, animal and bird that carries vertex animation textures: an
                instanced static mesh whose vertices are moved, and whose normals are replaced, from two
                textures (one column per vertex, one row per frame), per instance.
  import_vat()  what import_assets.py does for an asset whose sidecar has a "vat" block.

Per-instance custom data of M_Life (written every frame by FWbLifeRender, Source/Waybill/Private/WbLifeRender.cpp):
  0 random 0..1          1 shade (brightness around 1)
  2 row A                3 row A, last frame          the clip that is playing: a row of the textures, fractional
                                                      (row A below zero: the rest pose, when the figure is too small to see move)
  4 row B                5 row B, last frame          the clip it is blending to (or from)
  6 blend 0..1 from A to B
The "last frame" values feed the previous-frame switch, so limbs get true motion vectors (no smear under
temporal upscaling). Rows are absolute: the game adds the clip's first row and wraps loops itself.

Textures hold Blender asset axes in metres (front -Y, up +Z); Unreal's local space is (x, -y, z) * 100.
"""
import os

import unreal

from content_lib import EAL, F1, F3, GEN, MAT, MEL, MP, TEX, Graph, import_file, load, log

S = unreal.MaterialSamplerType
VAT_TEX = f"{TEX}/Life"
REV = "1"                  # bump when animated assets must be imported again

# One column per vertex: u is snapped to the texel centre, so filtering never mixes neighbouring vertices;
# v runs between two row centres, so the bilinear filter is the blend between two frames.
VAT = r"""
ONormal = float3(0.0, 0.0, 0.0);
if (RowA < -0.5) { return float3(0.0, 0.0, 0.0); }      // too small on screen to see it move: the rest pose, no texture read
float col = (floor(UV.x * Size.x) + 0.5) / Size.x;
float invRows = 1.0 / Size.y;
float3 pa = Texture2DSampleLevel(PosTex, PosTexSampler, float2(col, (clamp(RowA, 0.0, Size.y - 1.0) + 0.5) * invRows), 0).xyz;
float3 na = Texture2DSampleLevel(NrmTex, NrmTexSampler, float2(col, (clamp(RowA, 0.0, Size.y - 1.0) + 0.5) * invRows), 0).xyz;
if (Blend > 0.002)
{
    float3 pb = Texture2DSampleLevel(PosTex, PosTexSampler, float2(col, (clamp(RowB, 0.0, Size.y - 1.0) + 0.5) * invRows), 0).xyz;
    float3 nb = Texture2DSampleLevel(NrmTex, NrmTexSampler, float2(col, (clamp(RowB, 0.0, Size.y - 1.0) + 0.5) * invRows), 0).xyz;
    pa = lerp(pa, pb, Blend);
    na = lerp(na, nb, Blend);
}
na = na * 2.0 - 1.0;
ONormal = float3(na.x, -na.y, na.z);
return float3(pa.x, -pa.y, pa.z) * 100.0;
"""


def _instance_to_world(g, node, pin=""):
    src = None
    for n in ("TRANSFORMSOURCE_INSTANCE", "TRANSFORMSOURCE_PARTICLE_WORLD", "TRANSFORMSOURCE_LOCAL"):
        if hasattr(unreal.MaterialVectorCoordTransformSource, n):
            src = getattr(unreal.MaterialVectorCoordTransformSource, n)
            break
    t = g.node(unreal.MaterialExpressionTransform, transform_source_type=src, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(node, pin, t, "")
    return t


def _black(name, hdr):
    """Default textures of the master (a 4 x 4 black image; never drawn: every instance sets its own)."""
    path = f"{VAT_TEX}/{name}"
    tex = load(path)
    if tex is not None:
        return tex
    import struct
    import tempfile
    import zlib

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    rgb = (128, 128, 255) if not hdr else (0, 0, 0)
    raw = b"".join(b"\x00" + bytes(rgb) * 4 for _ in range(4))
    f = os.path.join(tempfile.gettempdir(), f"{name}.png")
    with open(f, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 4, 4, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
    tex = next((a for a in import_file(f, VAT_TEX, name) if isinstance(a, unreal.Texture2D)), None)
    _data_texture(tex, hdr=False)
    EAL.save_loaded_asset(tex)
    return tex


def _data_texture(tex, hdr):
    """A texture that is numbers, not a picture: exact values, no mips, never streamed, rows blend linearly."""
    C = unreal.TextureCompressionSettings
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", C.TC_HDR if hdr else C.TC_VECTOR_DISPLACEMENTMAP)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
    tex.set_editor_property("never_stream", True)
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    for prop, value in (("max_texture_size", 0), ("power_of_two_mode", unreal.TexturePowerOfTwoSetting.NONE)):
        try:
            tex.set_editor_property(prop, value)
        except Exception as e:   # names differ a little between engine versions; the defaults are right for these
            log(f"vat texture: {prop} not set: {e}")


def build_life(asset_inputs):
    """M_Life. asset_inputs: build_materials.asset_inputs (the textures an imported glTF slot brings)."""
    g = Graph(MAT, "M_Life", tangent_space_normal=False, used_with_instanced_static_meshes=True)
    i = asset_inputs(g)
    pid = unreal.MaterialExpressionPerInstanceCustomData
    sw = unreal.MaterialExpressionPreviousFrameSwitch

    def now_and_before(index_now, index_before):
        a = g.node(pid, data_index=index_now, const_default_value=0.0)
        b = g.node(pid, data_index=index_before, const_default_value=0.0)
        s = g.node(sw)
        for node, names in ((a, ("Current Frame", "CurrentFrame")), (b, ("Previous Frame", "PreviousFrame"))):
            if not any(MEL.connect_material_expressions(node, "", s, n) for n in names):
                raise RuntimeError(f"previous-frame switch: none of the input names {names} connects")
        return s

    row_a = now_and_before(2, 3)
    row_b = now_and_before(4, 5)
    blend = g.node(pid, data_index=6, const_default_value=0.0)
    size = g.vector("VatSize", (1.0, 1.0, 0.0, 0.0))            # x: vertices (columns), y: rows
    uv = g.node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)
    pos_tex = g.tex_object("VatPos", _black("T_vat_default_pos", True), S.SAMPLERTYPE_LINEAR_COLOR)
    nrm_tex = g.tex_object("VatNrm", _black("T_vat_default_nrm", False), S.SAMPLERTYPE_LINEAR_COLOR)
    vat = g.custom(VAT, [("UV", uv), ("Size", size), ("RowA", row_a), ("RowB", row_b), ("Blend", blend), ("PosTex", pos_tex), ("NrmTex", nrm_tex)],
                   F3, "LifeVat", outputs=[("ONormal", F3)])
    g.out(_instance_to_world(g, vat), "", MP.MP_WORLD_POSITION_OFFSET)
    # The animated vertex normal, carried to the pixels; the slot's normal map keeps its detail on top of it.
    n_anim = g.node(unreal.MaterialExpressionVertexInterpolator)
    g.link(_instance_to_world(g, vat, "ONormal"), "", n_anim, "")
    vn = g.node(unreal.MaterialExpressionVertexNormalWS)
    normal = g.custom("float3 a = dot(A, A) > 0.01 ? normalize(A) : V;\nreturn normalize(a + (N - V) * D);", [("A", n_anim), ("N", i["nws"]), ("V", vn), ("D", g.scalar("NormalDetail", 1.0))], F3, "LifeNormal")
    g.out(i["col"], "", MP.MP_BASE_COLOR)
    g.out(i["rough"], "", MP.MP_ROUGHNESS)
    g.out(i["metal"], "", MP.MP_METALLIC)
    g.out(normal, "", MP.MP_NORMAL)
    g.out(i["ao"], "", MP.MP_AMBIENT_OCCLUSION)
    return g.finish()


def import_vat(asset_id, src_dir, vat):
    """The two textures of a sidecar's "vat" block. Returns (position texture, normal texture)."""
    out = []
    for key, hdr in (("pos", True), ("nrm", False)):
        path = os.path.join(src_dir, vat[key])
        if not os.path.exists(path):
            raise RuntimeError(f"{asset_id}: the sidecar names {vat[key]}, which is not there")
        name = f"T_{asset_id}_vat_{key}"
        dest = f"{VAT_TEX}/{name}"
        stamp = str(int(os.path.getmtime(path)))
        tex = load(dest)
        if tex is None or EAL.get_metadata_tag(tex, "wb_src_mtime") != stamp:
            tex = next((a for a in import_file(path, VAT_TEX, name) if isinstance(a, unreal.Texture2D)), None)
            if tex is None:
                raise RuntimeError(f"{asset_id}: {path} did not import as a texture")
            _data_texture(tex, hdr)
            EAL.set_metadata_tag(tex, "wb_src_mtime", stamp)
            EAL.save_loaded_asset(tex)
        w, h = tex.blueprint_get_size_x(), tex.blueprint_get_size_y()
        if (w, h) != (int(vat["verts"]), int(vat["rows"])):
            raise RuntimeError(f"{asset_id}: {vat[key]} is {w} x {h}, the sidecar says {vat['verts']} x {vat['rows']}")
        out.append(tex)
    return out[0], out[1]


def extend_bounds(mesh, sidecar, vat):
    """The mesh's bounds must hold every frame of every clip, or instances are culled while still in view."""
    b, a = sidecar.get("bounds"), vat.get("bounds")
    if not b or not a:
        return
    # Blender metres to Unreal local centimetres: (x, -y, z) * 100, so min and max of y swap.
    neg = unreal.Vector(max(b["min"][0] - a["min"][0], 0.0) * 100.0 + 2.0, max(a["max"][1] - b["max"][1], 0.0) * 100.0 + 2.0, max(b["min"][2] - a["min"][2], 0.0) * 100.0 + 2.0)
    pos = unreal.Vector(max(a["max"][0] - b["max"][0], 0.0) * 100.0 + 2.0, max(b["min"][1] - a["min"][1], 0.0) * 100.0 + 2.0, max(a["max"][2] - b["max"][2], 0.0) * 100.0 + 2.0)
    mesh.set_editor_property("negative_bounds_extension", neg)
    mesh.set_editor_property("positive_bounds_extension", pos)
