"""Read-only: how a building and a bush differ after import (colour's question, 16 November): vertex colours, Nanite,
build settings, LODs, and the Interchange pipeline stored with the asset."""
import unreal
sub = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
def show(cid):
    cat, aid = cid.split("/", 1)
    sm = unreal.EditorAssetLibrary.load_asset(f"/Game/Generated/Assets/{cat}/{aid}/SM_{aid}")
    if not sm:
        unreal.log(f"=== CMP {cid}: none"); return
    ns = sm.get_editor_property("nanite_settings")
    nan = {k: str(ns.get_editor_property(k)) for k in ("enabled", "shape_preservation", "keep_percent_triangles", "fallback_percent_triangles", "position_precision", "trim_relative_error") if hasattr(ns, k) or True}
    try:
        b = sub.get_lod_build_settings(sm, 0)
        bs = {k: str(b.get_editor_property(k)) for k in ("generate_lightmap_u_vs", "use_full_precision_u_vs", "recompute_normals", "recompute_tangents", "use_high_precision_tangent_basis", "remove_degenerates")}
    except Exception as e:
        bs = str(e)
    lods = sub.get_lod_count(sm)
    cols = sub.has_vertex_colors(sm)
    pipe = "?"
    try:
        aid_ = sm.get_editor_property("asset_import_data")
        pipe = type(aid_).__name__
        if hasattr(aid_, "get_pipelines"):
            ps = aid_.get_pipelines()
            out = []
            for p in ps:
                try:
                    cm = p.get_editor_property("common_meshes_properties")
                    out.append(f"{type(p).__name__}: vc {cm.get_editor_property('vertex_color_import_option')}")
                except Exception as e:
                    out.append(f"{type(p).__name__}")
            pipe += " " + "; ".join(out)
    except Exception as e:
        pipe += f" ({e})"
    tris = sm.get_num_triangles(0)
    unreal.log(f"=== CMP {cid}: colours {cols}; tris {tris}; lods {lods}; nanite {nan}; build {bs}; import {pipe}")
for c in ["building/house_1890_terrace_a", "building/flats_1960_slab_a", "nature/bush_a_foliage", "prop/prop_town_paint_test"]:
    try:
        show(c)
    except Exception as e:
        unreal.log(f"=== CMP {c}: error {e}")
