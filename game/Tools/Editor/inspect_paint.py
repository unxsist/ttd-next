"""Read only: do paint codes reach the game? For each asset id given (default: a few painted ones), the alpha bytes of the
imported static mesh's vertex colours (LOD 0 mesh description) and the PaintEra of its material instances.

    tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Editor/inspect_paint.py [category/id ...]
Prints lines starting PAINT_INSPECT. Saves nothing.
"""
import sys
from collections import Counter

import unreal

DEFAULT = ["prop/prop_town_paint_test", "building/bank_1890_a", "building/baths_1968_a", "building/flats_2000_infill_a",
           "building/house_1890_terrace_e"]
MEL = unreal.MaterialEditingLibrary


def log(s):
    unreal.log("PAINT_INSPECT " + s)


def inspect(path_id):
    cat, aid = path_id.split("/", 1)
    sm = unreal.load_asset(f"/Game/Generated/Assets/{cat}/{aid}/SM_{aid}")
    if sm is None:
        log(f"{path_id}: no mesh")
        return
    try:
        desc = sm.get_static_mesh_description(0)
        n = desc.get_vertex_instance_count()
        hist = Counter()
        for i in range(n):
            c = desc.get_vertex_instance_color(unreal.VertexInstanceID(i))
            hist[int(round(c.a * 255.0))] += 1
        codes = {b: k for b, k in hist.items() if 15 <= b <= 239}
        log(f"{path_id}: {n} vertex instances; alpha 255: {hist.get(255, 0)}; code bytes {sorted(codes.items())[:24]}; other {sorted((b, k) for b, k in hist.items() if b != 255 and b not in codes)[:12]}")
    except Exception as e:
        log(f"{path_id}: mesh description unreadable: {e}")
    for i, slot in enumerate(sm.get_editor_property("static_materials")):
        mi = slot.get_editor_property("material_interface")
        if mi is None:
            continue
        try:
            pe = MEL.get_material_instance_scalar_parameter_value(mi, "PaintEra")
        except Exception:
            pe = "n/a"
        parent = mi.get_editor_property("parent").get_name() if hasattr(mi, "get_editor_property") and isinstance(mi, unreal.MaterialInstance) else "-"
        log(f"{path_id}:   slot {slot.get_editor_property('material_slot_name')}: {mi.get_name()} (parent {parent}) PaintEra {pe}")


for p in (sys.argv[1:] or DEFAULT):
    inspect(p)
log("done")
