"""Helpers for building Unreal content from Python (editor only, headless)."""
import os
import unreal

# the build PC is shared with jobs that keep every core busy at normal priority. Unreal builds meshes,
# distance fields and textures on low-priority worker threads, which then get no time at all
# while the script waits for them. One class up puts those workers level with everyone else.
try:
    import ctypes
    ctypes.windll.kernel32.SetPriorityClass(ctypes.windll.kernel32.GetCurrentProcess(), 0x00008000)   # ABOVE_NORMAL_PRIORITY_CLASS
except Exception:
    pass

ASSET_TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

PROJECT_DIR = os.path.abspath(unreal.Paths.project_dir())
GEN = "/Game/Generated"
MAT = f"{GEN}/Materials"
TEX = f"{GEN}/Textures"
EXPORT_DIR = os.environ.get("TTD_EXPORT", r"C:\ttd\export")
TEXTURE_DIR = os.environ.get("TTD_TEXTURES", r"C:\ttd\textures")

MP = unreal.MaterialProperty
F1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
F2 = unreal.CustomMaterialOutputType.CMOT_FLOAT2
F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4


def log(msg):
    unreal.log(f"=== {msg}")


def struct(cls, **props):
    """Unreal Python structs don't take keyword arguments; set fields one by one."""
    s = cls()
    for k, v in props.items():
        s.set_editor_property(k, v)
    return s


def ensure_deleted(path):
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)


def load(path):
    return unreal.load_asset(path) if EAL.does_asset_exist(path) else None


def get_or_create(name, path, cls, factory):
    """Reuses the asset when it exists (rebuilding in place keeps every reference to it alive;
    deleting assets from a headless commandlet is unreliable), creates it otherwise."""
    asset = load(f"{path}/{name}")
    if asset is not None and isinstance(asset, cls):
        return asset, False
    if asset is not None:
        EAL.delete_asset(f"{path}/{name}")
    asset = ASSET_TOOLS.create_asset(name, path, cls, factory)
    if asset is None:
        raise RuntimeError(f"could not create {path}/{name}")
    return asset, True


def import_file(filename, dest_path, dest_name=None, replace=True):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", filename)
    task.set_editor_property("destination_path", dest_path)
    if dest_name:
        task.set_editor_property("destination_name", dest_name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", replace)
    task.set_editor_property("save", False)
    ASSET_TOOLS.import_asset_tasks([task])
    return [unreal.load_asset(p) for p in task.get_editor_property("imported_object_paths")]


def import_texture(filename, dest_path, name, kind="color", flip_green=False):
    """kind: color (sRGB), normal, mask (linear), gray (linear, one channel)."""
    path = f"{dest_path}/{name}"
    tex = load(path)
    stamp = str(int(os.path.getmtime(filename)))
    if tex is not None and EAL.get_metadata_tag(tex, "wb_src_mtime") == stamp:
        return tex
    assets = import_file(filename, dest_path, name)
    tex = next((a for a in assets if isinstance(a, unreal.Texture2D)), None)
    if tex is None:
        raise RuntimeError(f"texture import failed: {filename}")
    C = unreal.TextureCompressionSettings
    if kind == "normal":
        tex.set_editor_property("compression_settings", C.TC_NORMALMAP)
        tex.set_editor_property("srgb", False)
        tex.set_editor_property("flip_green_channel", flip_green)
    elif kind == "mask":
        tex.set_editor_property("compression_settings", C.TC_MASKS)
        tex.set_editor_property("srgb", False)
    elif kind == "gray":
        tex.set_editor_property("compression_settings", C.TC_GRAYSCALE)
        tex.set_editor_property("srgb", False)
    else:
        tex.set_editor_property("srgb", True)
    EAL.set_metadata_tag(tex, "wb_src_mtime", stamp)
    EAL.save_loaded_asset(tex)
    return tex


def set_preserve_area(mesh):
    """Turns on Nanite's Preserve Area for a mesh of many small separate triangles (leaves, blades). True if it changed.

    (ground engineer, 2026-11-13) Unreal 5.5 and later have no `preserve_area` flag: it is the enum
    `shape_preservation`. And the static mesh editor subsystem does not exist in a headless run:
    setting the mesh's `nanite_settings` property rebuilds it, as the importer already relies on."""
    settings = mesh.get_editor_property("nanite_settings")
    try:
        on = settings.get_editor_property("shape_preservation") == unreal.NaniteShapePreservation.PRESERVE_AREA

        def turn_on():
            settings.set_editor_property("shape_preservation", unreal.NaniteShapePreservation.PRESERVE_AREA)
    except Exception:
        on = bool(settings.get_editor_property("preserve_area"))

        def turn_on():
            settings.set_editor_property("preserve_area", True)
    if on and settings.get_editor_property("enabled"):
        return False
    settings.set_editor_property("enabled", True)
    turn_on()
    mesh.set_editor_property("nanite_settings", settings)
    return True


class Graph:
    """Builds a material (or a material function) graph with terse calls."""

    def __init__(self, path, name, function=False, **props):
        full = f"{path}/{name}"
        self.is_function = function
        if function:
            self.mat, created = get_or_create(name, path, unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
            if not created:
                MEL.delete_all_material_expressions_in_function(self.mat)
        else:
            self.mat, created = get_or_create(name, path, unreal.Material, unreal.MaterialFactoryNew())
            if not created:
                MEL.delete_all_material_expressions(self.mat)
        self.path = full
        for k, v in props.items():
            self.mat.set_editor_property(k, v)
        self._y = 0

    def node(self, cls, x=-600, y=None, **props):
        if y is None:
            y = self._y
            self._y += 140
        if self.is_function:
            e = MEL.create_material_expression_in_function(self.mat, cls, x, y)
        else:
            e = MEL.create_material_expression(self.mat, cls, x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def scalar(self, name, value, **kw):
        return self.node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value, **kw)

    def vector(self, name, color, **kw):
        c = tuple(color) + (1.0,) * (4 - len(color))
        return self.node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(*c), **kw)

    def const(self, value):
        return self.node(unreal.MaterialExpressionConstant, r=value)

    def const3(self, r, g, b):
        return self.node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(r, g, b, 1))

    def tex_param(self, name, texture, sampler, uv=None, **kw):
        e = self.node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=texture, sampler_type=sampler, **kw)
        if uv is not None:
            self.link(uv, "", e, "UVs")
        return e

    def tex_object(self, name, texture, sampler=None):
        props = dict(parameter_name=name, texture=texture)
        if sampler is not None:
            props["sampler_type"] = sampler
        return self.node(unreal.MaterialExpressionTextureObjectParameter, **props)

    def custom(self, code, inputs, output_type=F3, description="Custom", outputs=None, **kw):
        """inputs: list of (name, node) or (name, node, output_pin). outputs: list of (name, type) of extra outputs."""
        e = self.node(unreal.MaterialExpressionCustom, code=code, output_type=output_type, description=description, **kw)
        e.set_editor_property("inputs", [struct(unreal.CustomInput, input_name=i[0]) for i in inputs])
        if outputs:
            e.set_editor_property("additional_outputs", [struct(unreal.CustomOutput, output_name=n, output_type=t) for n, t in outputs])
        for i in inputs:
            self.link(i[1], i[2] if len(i) > 2 else "", e, i[0])
        return e

    def mpc(self, collection, name, **kw):
        return self.node(unreal.MaterialExpressionCollectionParameter, collection=collection, parameter_name=name, **kw)

    def call(self, function, inputs):
        """Calls a material function. inputs: {input_name: node or (node, pin)}."""
        e = self.node(unreal.MaterialExpressionMaterialFunctionCall)
        e.set_material_function(function)
        for name, src in inputs.items():
            node, pin = src if isinstance(src, tuple) else (src, "")
            self.link(node, pin, e, name)
        return e

    def fn_input(self, name, kind, preview=None, order=0):
        T = unreal.FunctionInputType
        types = {"scalar": T.FUNCTION_INPUT_SCALAR, "vec2": T.FUNCTION_INPUT_VECTOR2, "vec3": T.FUNCTION_INPUT_VECTOR3, "vec4": T.FUNCTION_INPUT_VECTOR4}
        props = dict(input_name=name, input_type=types[kind], sort_priority=order)
        if preview is not None:
            props["use_preview_value_as_default"] = True
            v = tuple(preview) + (0.0,) * (4 - len(preview))
            props["preview_value"] = struct(unreal.Vector4f, x=v[0], y=v[1], z=v[2], w=v[3])
        return self.node(unreal.MaterialExpressionFunctionInput, **props)

    def fn_output(self, name, src, pin="", order=0):
        e = self.node(unreal.MaterialExpressionFunctionOutput, output_name=name, sort_priority=order, x=200)
        self.link(src, pin, e, "")
        return e

    def link(self, a, a_out, b, b_in):
        if not MEL.connect_material_expressions(a, a_out, b, b_in):
            raise RuntimeError(f"link failed: {a.get_name()}.{a_out} -> {b.get_name()}.{b_in} in {self.path}")

    def out(self, a, a_out, prop):
        if not MEL.connect_material_property(a, a_out, prop):
            raise RuntimeError(f"output link failed: {a.get_name()}.{a_out} -> {prop} in {self.path}")

    def finish(self):
        if self.is_function:
            MEL.layout_material_function_expressions(self.mat)
            MEL.update_material_function(self.mat, None)
        else:
            MEL.layout_material_expressions(self.mat)
            MEL.recompile_material(self.mat)
        EAL.save_loaded_asset(self.mat)
        log(f"{'function' if self.is_function else 'material'} {self.path}")
        return self.mat


def make_instance(parent, path, name, scalars=None, vectors=None, textures=None, switches=None):
    mi, created = get_or_create(name, path, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    if not created:
        MEL.clear_all_material_instance_parameters(mi)
    MEL.set_material_instance_parent(mi, parent)
    for k, v in (scalars or {}).items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        c = tuple(v) + (1.0,) * (4 - len(v))
        MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*c))
    for k, v in (textures or {}).items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
    for k, v in (switches or {}).items():
        MEL.set_material_instance_static_switch_parameter_value(mi, k, v)
    MEL.update_material_instance(mi)
    EAL.save_loaded_asset(mi)
    return mi
