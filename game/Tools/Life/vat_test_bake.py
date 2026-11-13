"""A pipeline fixture, never art: bakes a crude walk and idle onto an existing static figure, in exactly the
format of docs/art/asset-contract.md ("Animated life"), so the engine half can be built and tested before
(and independently of) the artist's rigs.

  blender -b --factory-startup --python vat_test_bake.py -- <source.glb> <out dir> <asset id>

Writes <id>.glb (rest pose, second UV layer "vat"), <id>_vat_pos.exr, <id>_vat_nrm.png and <id>.json.
The motion is a leg swing about the hips and a sway: enough to see columns, rows, axes, normals, looping and
the stride in the engine. It goes to a folder of its own (WB_EXTRA_EXPORT for the importer), never to
C:\\ttd\\export, and its id starts with "zz_" so nobody takes it for an asset.
"""
import json
import math
import os
import struct
import sys
import zlib

import bpy
import numpy as np

FPS = 30


def save_png(path, a):
    u8 = (np.clip(a, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    h, w, c = u8.shape
    rows = np.zeros((h, w * c + 1), np.uint8)
    rows[:, 1:] = u8.reshape(h, w * c)

    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data))

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows.tobytes(), 6)) + chunk(b"IEND", b""))


def save_exr(path, a):
    """(rows, width, 3), top row first: 16-bit float RGB, raw."""
    h, w = a.shape[:2]
    im = bpy.data.images.new("_vat", w, h, alpha=False, float_buffer=True, is_data=True)
    px = np.ones((h, w, 4), np.float32)
    px[..., :3] = a[::-1]
    im.pixels.foreach_set(px.ravel())
    sc = bpy.context.scene
    st = sc.render.image_settings
    try:
        st.media_type = "IMAGE"
    except Exception:
        pass
    st.file_format, st.color_mode, st.color_depth, st.exr_codec = "OPEN_EXR", "RGB", "16", "ZIP"
    im.save_render(path, scene=sc)
    bpy.data.images.remove(im)
    back = bpy.data.images.load(path, check_existing=False)
    back.colorspace_settings.name = "Non-Color"
    b = np.empty(back.size[0] * back.size[1] * back.channels, np.float32)
    back.pixels.foreach_get(b)
    b = b.reshape(back.size[1], back.size[0], back.channels)[::-1, :, :3]
    bpy.data.images.remove(back)
    return float(np.abs(b - a).max())


def normals(P, tris):
    out = np.zeros_like(P)
    a, b, c = tris[:, 0], tris[:, 1], tris[:, 2]
    for f in range(len(P)):
        v = P[f]
        fn = np.cross(v[b] - v[a], v[c] - v[a])
        n = np.zeros_like(v)
        np.add.at(n, a, fn)
        np.add.at(n, b, fn)
        np.add.at(n, c, fn)
        out[f] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    return out


def rot_x(P, pivot, ang):
    """Rotates points about an X axis through pivot by per-point angles (radians)."""
    y, z = P[:, 1] - pivot[1], P[:, 2] - pivot[2]
    c, s = np.cos(ang), np.sin(ang)
    Q = P.copy()
    Q[:, 1] = pivot[1] + y * c - z * s
    Q[:, 2] = pivot[2] + y * s + z * c
    return Q


def walk(rest, frames, swing_deg, hip_z):
    """Legs swing about the hips, opposite on each side; the planted foot is held on the ground by lifting the body.
    Returns the frames and the stride: the ground the planted foot covers in a loop."""
    out = []
    below = np.clip((hip_z - rest[:, 2]) / 0.12, 0.0, 1.0)          # 0 at the hips, 1 a hand below
    side = np.where(rest[:, 0] >= 0.0, 1.0, -1.0)
    a = math.radians(swing_deg)
    for f in range(frames):
        ph = 2.0 * math.pi * f / frames
        ang = a * np.sin(ph + (side > 0) * math.pi) * below
        P = rot_x(rest, (0.0, 0.0, hip_z), ang)
        # the swinging leg lifts a little as it comes forward
        lift = 0.05 * np.clip(-np.cos(ph + (side > 0) * math.pi), 0.0, 1.0) * below
        P[:, 2] += lift
        P[:, 2] += -P[:, 2].min() + rest[:, 2].min()                # the lowest point stays on the ground
        out.append(P)
    # A planted foot moves back by 2 * leg * sin(a) per half loop: that is the ground covered.
    return np.asarray(out, np.float32), round(4.0 * hip_z * math.sin(a), 3)


def idle(rest, frames):
    out = []
    for f in range(frames):
        ph = 2.0 * math.pi * f / frames
        P = rest.copy()
        lean = math.radians(1.6) * math.sin(ph)
        h = np.clip(rest[:, 2] / 1.7, 0.0, 1.0)
        P[:, 0] += np.sin(lean) * rest[:, 2] * h
        P[:, 1] += 0.012 * math.sin(2.0 * ph) * h
        out.append(P)
    return np.asarray(out, np.float32)


def main():
    src, out_dir, asset_id = sys.argv[sys.argv.index("--") + 1:][:3]
    os.makedirs(out_dir, exist_ok=True)
    for o in list(bpy.data.objects):
        bpy.data.objects.remove(o)
    bpy.ops.import_scene.gltf(filepath=src, merge_vertices=True)
    ob = next(o for o in bpy.context.scene.objects if o.type == "MESH")
    bpy.context.view_layer.objects.active = ob
    for o in bpy.context.scene.objects:
        o.select_set(o is ob)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    me = ob.data
    nv = len(me.vertices)
    if nv > 4096:
        raise SystemExit(f"{nv} vertices: over 4096")
    rest = np.empty(nv * 3, np.float32)
    me.vertices.foreach_get("co", rest)
    rest = rest.reshape(nv, 3)
    me.calc_loop_triangles()
    tris = np.empty(len(me.loop_triangles) * 3, np.int32)
    me.loop_triangles.foreach_get("vertices", tris)
    tris = tris.reshape(-1, 3)

    height = float(rest[:, 2].max())
    w, stride = walk(rest, 32, 24.0, 0.53 * height)
    clips = [{"name": "idle", "frames": idle(rest, 90), "loop": True},
             {"name": "walk", "frames": w, "loop": True, "stride_m": stride}]
    rest0 = clips[0]["frames"][0]
    rows_p, rows_n, listing, row = [], [], [], 0
    lo, hi = rest0.min(0).copy(), rest0.max(0).copy()
    for c in clips:
        P = c["frames"]
        N = normals(P.astype(np.float64), tris).astype(np.float32)
        rows_p += [P - rest0, (P[0] - rest0)[None]]
        rows_n += [N, N[0][None]]
        lo, hi = np.minimum(lo, P.min((0, 1))), np.maximum(hi, P.max((0, 1)))
        e = {"name": c["name"], "row": row, "frames": len(P), "loop": True}
        if "stride_m" in c:
            e["stride_m"] = c["stride_m"]
        listing.append(e)
        row += len(P) + 1
    pos, nrm = np.concatenate(rows_p, 0), np.concatenate(rows_n, 0)
    err = save_exr(os.path.join(out_dir, asset_id + "_vat_pos.exr"), pos)
    save_png(os.path.join(out_dir, asset_id + "_vat_nrm.png"), nrm * 0.5 + 0.5)

    me.vertices.foreach_set("co", rest0.ravel())
    li = np.empty(len(me.loops), np.int32)
    me.loops.foreach_get("vertex_index", li)
    first = me.uv_layers.active
    layer = me.uv_layers.new(name="vat", do_init=False)
    uv = np.stack([(li + 0.5) / nv, np.full(len(li), 0.5)], 1).astype(np.float32)
    layer.data.foreach_set("uv", uv.ravel())
    if first is not None:
        me.uv_layers.active = first
        first.active_render = True
    me.update()
    ob.name = me.name = asset_id
    bpy.ops.export_scene.gltf(filepath=os.path.join(out_dir, asset_id + ".glb"), export_format="GLB", use_selection=True, export_apply=True, export_yup=True,
                              export_normals=True, export_tangents=True, export_texcoords=True, export_materials="EXPORT", export_animations=False,
                              export_lights=False, export_cameras=False, export_draco_mesh_compression_enable=False, export_extras=False)
    side = {"id": asset_id, "category": "life", "footprint_tiles": None, "length": None,
            "bounds": {"min": [round(float(x), 4) for x in rest0.min(0)], "max": [round(float(x), 4) for x in rest0.max(0)]},
            "parts": [], "anchors": {}, "tris": int(len(tris)), "materials": [m.name for m in me.materials if m],
            "notes": "PIPELINE FIXTURE, NOT ART: a procedural leg swing baked by game/Tools/Life/vat_test_bake.py",
            "vat": {"pos": asset_id + "_vat_pos.exr", "nrm": asset_id + "_vat_nrm.png", "verts": int(nv), "rows": int(len(pos)), "fps": FPS,
                    "bounds": {"min": [round(float(x), 4) for x in lo], "max": [round(float(x), 4) for x in hi]},
                    "clips": listing, "exr_readback_error_m": round(err, 6)}}
    with open(os.path.join(out_dir, asset_id + ".json"), "w", encoding="utf-8") as f:
        json.dump(side, f, indent=1)
    print(f"VAT_TEST_OK {asset_id}: {nv} verts, {len(tris)} tris, {len(pos)} rows, stride {stride} m, exr error {err:.6f} m")


main()
