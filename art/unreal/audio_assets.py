"""Imports the game's sounds: every WAV under C:/ttd/audio/wav (made by tools/audio/elevenlabs/build.py, uploaded by
tools/audio/stage.sh) becomes a SoundWave under /Game/Sound with the same sub-path ("amb/meadow_loop.wav" ->
/Game/Sound/amb/meadow_loop). Names ending in _loop loop. Incremental: a sound already imported from an unchanged WAV
is skipped unless --force. The game finds them by name (game/Source/Waybill/Private/WbAudio.cpp).

    TILES_PROJECT=C:/dev/ttd-next-<label> tools/buildpc/tiles-ue.sh art/unreal/audio_assets.py [--force] [--src DIR]
"""
import os
import sys
import unreal

args = sys.argv[1:]
force = "--force" in args
src = "C:/ttd/audio/wav"
if "--src" in args:
    src = args[args.index("--src") + 1]

tools = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary
done, skipped, failed = 0, 0, 0
for root, _, files in os.walk(src):
    for f in sorted(files):
        if not f.lower().endswith(".wav"):
            continue
        path = os.path.join(root, f)
        rel = os.path.relpath(path, src).replace("\\", "/")
        sub = os.path.dirname(rel)
        name = os.path.splitext(os.path.basename(rel))[0]
        dest = "/Game/Sound" + ("/" + sub if sub else "")
        obj = f"{dest}/{name}"
        stamp = f"{os.path.getsize(path)}:{int(os.path.getmtime(path))}"
        if not force and eal.does_asset_exist(obj):
            a = eal.load_asset(obj)
            if a and eal.get_metadata_tag(a, "wb_src") == stamp:
                skipped += 1
                continue
        t = unreal.AssetImportTask()
        t.set_editor_property("filename", path)
        t.set_editor_property("destination_path", dest)
        t.set_editor_property("destination_name", name)
        t.set_editor_property("automated", True)
        t.set_editor_property("replace_existing", True)
        t.set_editor_property("save", False)
        tools.import_asset_tasks([t])
        a = eal.load_asset(obj)
        if not a:
            unreal.log_error(f"audio: could not import {rel}")
            failed += 1
            continue
        a.set_editor_property("looping", name.endswith("_loop"))
        eal.set_metadata_tag(a, "wb_src", stamp)
        eal.save_asset(obj, only_if_is_dirty=False)
        done += 1
unreal.log(f"=== AUDIO_IMPORT_OK imported {done}, unchanged {skipped}, failed {failed}")
