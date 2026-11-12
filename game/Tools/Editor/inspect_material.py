"""Prints what is wired to every Custom node of a material or material function (a headless check that links survived).

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/inspect_material.py /Game/Generated/Materials/MF_SeasonSurface
"""
import sys
import unreal

for path in sys.argv[1:]:
    asset = unreal.load_asset(path)
    if asset is None:
        unreal.log(f"=== {path}: not found")
        continue
    it = unreal.ObjectIterator()
    count = 0
    for obj in it:
        if isinstance(obj, unreal.MaterialExpressionCustom) and obj.get_outer() == asset or (isinstance(obj, unreal.MaterialExpressionCustom) and asset.get_path_name() in obj.get_path_name()):
            count += 1
            names = []
            for i in obj.get_editor_property("inputs"):
                e = i.get_editor_property("input").get_editor_property("expression")
                names.append(f"{i.get_editor_property('input_name')}<-{e.get_name() if e else 'NONE'}")
            unreal.log(f"=== {path} custom '{obj.get_editor_property('description')}': " + ", ".join(names))
    unreal.log(f"=== {path}: {count} custom nodes")
