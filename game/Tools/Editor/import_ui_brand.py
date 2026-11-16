# Imports the brand's and the build cards' pictures as UI textures (2026-11-16; tools/brand/README.md).
# tools/buildpc/ue-editor-python.sh game/Tools/Editor/import_ui_brand.py [<source dir on the build PC>]
# The source (default C:/ttd/export/ui) holds T_Logo_Freightbound.png, T_Emblem_Freightbound.png and Cards/T_Card_*.png;
# each becomes /Game/Generated/UI/<name> (Cards under /Game/Generated/UI/Cards): sRGB, UI compression (BGRA, no
# block artefacts on text-like edges), no mips, the UI LOD group, never streamed. /Game/Generated is always cooked
# (Config/DefaultGame.ini), so a package carries them although no asset refers to them.
import os
import sys
import unreal

SRC = next((a for a in sys.argv[1:] if not a.startswith("-")), "C:/ttd/export/ui").replace("\\", "/")
DEST = "/Game/Generated/UI"


def textures(src):
    for root, _dirs, files in os.walk(src):
        rel = os.path.relpath(root, src).replace("\\", "/")
        for f in sorted(files):
            if f.lower().endswith(".png") and f.startswith("T_"):
                yield os.path.join(root, f).replace("\\", "/"), DEST if rel == "." else DEST + "/" + rel


def main():
    items = list(textures(SRC))
    if not items:
        unreal.log_error("=== IMPORT_UI_BRAND no pictures in " + SRC)
        return
    tasks = []
    for path, dest in items:
        t = unreal.AssetImportTask()
        t.filename = path
        t.destination_path = dest
        t.destination_name = os.path.splitext(os.path.basename(path))[0]
        t.replace_existing = True
        t.automated = True
        t.save = False
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    ok = 0
    for t in tasks:
        for obj_path in t.imported_object_paths:
            tex = unreal.load_asset(obj_path)
            if not isinstance(tex, unreal.Texture2D):
                continue
            tex.set_editor_property("srgb", True)
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
            tex.set_editor_property("never_stream", True)
            tex.set_editor_property("filter", unreal.TextureFilter.TF_BILINEAR)
            unreal.EditorAssetLibrary.save_loaded_asset(tex, False)
            ok += 1
    unreal.log("=== IMPORT_UI_BRAND imported %d of %d from %s" % (ok, len(items), SRC))


main()
