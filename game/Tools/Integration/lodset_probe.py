"""Does Interchange combine a .glb's <id>_LOD0/1/2 meshes into one mesh with LODs? Imports the file into a scratch folder,
prints each static mesh it made with its LOD count and triangles per LOD, then deletes the folder.
    tools/buildpc/ue-editor-python.sh --no-sync --no-build game/Tools/Integration/lodset_probe.py <path to .glb>"""
import os
import sys

import unreal

sys.path.append(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "Editor"))
from content_lib import EAL, import_file  # noqa: E402

path = sys.argv[1]
tmp = "/Game/Generated/_lodprobe"
if EAL.does_directory_exist(tmp):
    EAL.delete_directory(tmp)
made = import_file(path, tmp)
for a in made:
    if isinstance(a, unreal.StaticMesh):
        n = a.get_num_lods()
        print(f"LODPROBE {a.get_name()}: {n} LODs, tris {[a.get_num_triangles(i) for i in range(n)]}")
print(f"LODPROBE {len(made)} objects from {os.path.basename(path)}")
EAL.delete_directory(tmp)
