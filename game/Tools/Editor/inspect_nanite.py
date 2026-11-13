"""Prints the Nanite settings a static mesh has in this engine version (property names change between versions)."""
import os
import sys

sys.path.append(os.path.dirname(__file__))
import unreal  # noqa: E402
from content_lib import log  # noqa: E402

s = unreal.MeshNaniteSettings()
names = [n for n in dir(s) if not n.startswith("_")]
log("MeshNaniteSettings: " + ", ".join(names))
for enum_name in ("NaniteShapePreservation", "NaniteFallbackTarget", "NaniteGenerateFallback"):
    e = getattr(unreal, enum_name, None)
    log(f"{enum_name}: " + (", ".join(n for n in dir(e) if n.isupper()) if e else "not in this engine"))
for prop in ("shape_preservation", "preserve_area", "enabled", "keep_percent_triangles"):
    try:
        log(f"  {prop} = {s.get_editor_property(prop)}")
    except Exception as ex:  # noqa: BLE001
        log(f"  {prop}: {str(ex)[:90]}")
