"""A figure's lower levels of detail (sidecar vat.lods: <id>_lod1.glb, _lod2.glb) copied into its imported mesh as LOD1
and LOD2, in a FULL editor session (the import commandlet has no StaticMeshEditorSubsystem and its old library refuses
the copy). Screen sizes from the sidecar (1.0 / 0.04 / 0.012), LOD0's materials, full-precision UVs (the vat column),
Nanite stays off. Saves each mesh; quits the editor at the end.
    UnrealEditor.exe <uproject> -ExecutePythonScript="<this file> [id prefix ...]" -unattended -nosplash -RenderOffscreen
    (tools/integration/imports/people_lods.sh runs it in the spare checkout)"""
import json
import os
import sys

import unreal

EAL = unreal.EditorAssetLibrary
SMES = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
EXPORT = os.environ.get("TTD_EXPORT", r"C:\ttd\export")
args = [a for a in sys.argv[1:] if not a.startswith("-")]


def log(m):
    unreal.log(f"=== PEOPLE_LODS {m}")


def import_scratch(path, folder):
    task = unreal.AssetImportTask()
    task.filename = path
    task.destination_path = folder
    task.automated = True
    task.save = False
    task.replace_existing = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    out = []
    for p in task.imported_object_paths or []:
        a = unreal.load_asset(p)
        if isinstance(a, unreal.StaticMesh):
            out.append(a)
    return out


def main():
    manifest = os.path.join(unreal.Paths.project_dir(), "Content", "Data", "assets.json")
    with open(manifest, encoding="utf-8") as f:
        assets = json.load(f)["assets"]
    done = failed = 0
    for aid, e in sorted(assets.items()):
        if e.get("category") != "life" or (args and not any(aid.startswith(a) for a in args)):
            continue
        lods = ((e.get("sidecar") or {}).get("vat") or {}).get("lods") or []
        if not lods:
            continue
        mesh = unreal.load_asset(e["mesh"])
        if mesh is None:
            continue
        if mesh.get_num_lods() >= len(lods) + 1:
            continue        # done before
        ok = True
        for i, lod in enumerate(lods, start=1):
            path = os.path.join(EXPORT, "life", lod.get("mesh", ""))
            tmp = f"/Game/Generated/_lodtmp/{aid}_lod{i}"
            src = import_scratch(path, tmp) if os.path.exists(path) else []
            got = SMES.set_lod_from_static_mesh(mesh, i, src[0], 0, True) if src else -1
            if EAL.does_directory_exist(tmp):
                EAL.delete_directory(tmp)
            if got != i:
                log(f"{aid}: LOD{i} not set ({'no scratch mesh' if not src else f'returned {got}'})")
                ok = False
                break
            build = SMES.get_lod_build_settings(mesh, i)
            build.set_editor_property("generate_lightmap_u_vs", False)
            build.set_editor_property("use_full_precision_u_vs", True)
            SMES.set_lod_build_settings(mesh, i, build)
        if not ok:
            failed += 1
            continue
        sizes = [1.0] + [float(l.get("screen_size", 0.0)) for l in lods]
        try:
            SMES.set_lod_screen_sizes(mesh, sizes)
        except Exception as ex:  # noqa: BLE001
            mesh.set_editor_property("auto_compute_lod_screen_size", False)
            log(f"{aid}: screen sizes by property ({ex})")
        EAL.save_loaded_asset(mesh)
        done += 1
        log(f"{aid}: {mesh.get_num_lods()} LODs, tris {[mesh.get_num_triangles(k) for k in range(mesh.get_num_lods())]}, sizes {sizes}")
    log(f"DONE {done} figures with LODs, {failed} failed")


try:
    main()
finally:
    unreal.SystemLibrary.quit_editor()
