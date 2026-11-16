"""Read-only probe of the paint codes after import (integrator, 16 November, for colour and the plan):
for each asset, whether the mesh kept vertex colours, and the PaintEra of each slot's material instance;
then a glTF export of the first asset so its COLOR_0 alpha bytes can be read back exactly.
    tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Integration/paint_probe.py <category/id> [...]
Logs lines starting "=== PAINT"."""
import os
import sys

import unreal

out_dir = "C:/ttd/tmp/paint_probe"
ids = sys.argv[1:] or ["prop/prop_town_paint_test"]
lib = unreal.get_default_object(unreal.StaticMeshEditorSubsystem)   # (EditorStaticMeshLibrary.has_vertex_colors is a stub in 5.8: always False)
mel = unreal.MaterialEditingLibrary
for k, cid in enumerate(ids):
    cat, aid = cid.split("/", 1)
    path = f"/Game/Generated/Assets/{cat}/{aid}/SM_{aid}"
    sm = unreal.EditorAssetLibrary.load_asset(path)
    if not sm:
        unreal.log(f"=== PAINT {cid}: no mesh at {path}")
        continue
    try:
        hv = lib.has_vertex_colors(sm)
    except Exception as e:      # noqa: BLE001
        hv = f"? ({e})"
    eras = []
    mats = sm.get_editor_property("static_materials")
    for m in mats:
        mi = m.get_editor_property("material_interface")
        slot = str(m.get_editor_property("material_slot_name"))
        era = None
        parent = None
        if isinstance(mi, unreal.MaterialInstance):
            try:
                era = mel.get_material_instance_scalar_parameter_value(mi, "PaintEra")
            except Exception as e:  # noqa: BLE001
                era = f"? ({e})"
            p = mi.get_editor_property("parent")
            parent = p.get_name() if p else None
        eras.append(f"{slot}:{parent}:{era}")
    unreal.log(f"=== PAINT {cid}: vertex colours {hv}; slots {len(mats)}: " + ", ".join(eras))
    if k == 0:
        os.makedirs(out_dir, exist_ok=True)
        try:
            opts = unreal.GLTFExportOptions()
            ok = unreal.GLTFExporter.export_to_gltf(sm, f"{out_dir}/{aid}.gltf", opts, set())
            unreal.log(f"=== PAINT exported {out_dir}/{aid}.gltf: {ok}")
        except Exception as e:  # noqa: BLE001
            unreal.log(f"=== PAINT no glTF export: {e}")
