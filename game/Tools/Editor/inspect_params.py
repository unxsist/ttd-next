"""Prints the parameters of a material with their default values.

  tools/buildpc/ue-editor-python.sh game/Tools/Editor/inspect_params.py /Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud
"""
import sys
import unreal

MEL = unreal.MaterialEditingLibrary
for path in sys.argv[1:]:
    m = unreal.load_asset(path)
    if m is None:
        unreal.log(f"=== {path}: not found")
        continue
    for n in MEL.get_scalar_parameter_names(m):
        unreal.log(f"=== {path} scalar {n} = {MEL.get_material_default_scalar_parameter_value(m, n)}")
    for n in MEL.get_vector_parameter_names(m):
        v = MEL.get_material_default_vector_parameter_value(m, n)
        unreal.log(f"=== {path} vector {n} = ({v.r:.4f}, {v.g:.4f}, {v.b:.4f}, {v.a:.4f})")
    for n in MEL.get_texture_parameter_names(m):
        t = MEL.get_material_default_texture_parameter_value(m, n)
        unreal.log(f"=== {path} texture {n} = {t.get_path_name() if t else None}")
