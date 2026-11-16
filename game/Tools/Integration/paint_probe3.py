"""Independent read of an imported mesh's vertex colours (read only)."""
import unreal
sm = unreal.EditorAssetLibrary.load_asset("/Game/Generated/Assets/prop/prop_town_paint_test/SM_prop_town_paint_test")
d = sm.get_static_mesh_description(0)
unreal.log("=== P3 desc methods: " + " ".join(m for m in dir(d) if not m.startswith("_")))
sub = None
for how in ("subsys", "cdo"):
    try:
        sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem) if how == "subsys" else unreal.get_default_object(unreal.StaticMeshEditorSubsystem)
        if sub:
            unreal.log(f"=== P3 {how}: has_vertex_colors {sub.has_vertex_colors(sm)}, has_instance {getattr(sub, 'has_instance_vertex_colors', lambda x: '?')}")
    except Exception as e:
        unreal.log(f"=== P3 {how}: {e}")
