"""Test of lib.gpulock's child renders and bakes (15 November): after each GPU step this process must hold no video
memory, and the results must be real. Run: tools/buildpc/bl.sh integrator art/blender/integration/gpuchild_test.py"""
import os
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import bpy  # noqa: E402
import numpy as np  # noqa: E402
from lib import bake, compat, gpulock, img, rig, shapes  # noqa: E402,F401

PID = os.getpid()
OUT = os.path.abspath(os.environ.get("TTD_OUT", "art/out/integrator"))
os.makedirs(OUT, exist_ok=True)


def vram(tag):
    ps = ("$x = Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory | "
          f"Where-Object {{ $_.Name -like 'pid_{PID}_*' }} | Measure-Object DedicatedUsage -Sum; [int]($x.Sum/1MB)")
    time.sleep(1.5)
    out = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout.strip()
    print(f"TEST VRAM {tag}: {out} MB", flush=True)
    return int(out or 0)


bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
bpy.ops.mesh.primitive_cube_add(size=2, location=(0, 0, 1))
cube = bpy.context.active_object
bpy.ops.mesh.primitive_plane_add(size=20)
bpy.ops.object.light_add(type="SUN", location=(3, -3, 6))
bpy.ops.object.camera_add(location=(6, -6, 5), rotation=(1.0, 0, 0.785))
sc.camera = bpy.context.active_object
compat.setup_hip(sc, True)
sc.cycles.samples = 16
sc.render.resolution_x, sc.render.resolution_y = 480, 270
vram("before")
t = time.time()
sc.render.filepath = os.path.join(OUT, "gpuchild_still.png")
gpulock.render(label="(test still)")
ok_still = os.path.exists(sc.render.filepath) and os.path.getmtime(sc.render.filepath) > t
print(f"TEST still written: {ok_still}  {time.time() - t:.1f} s")
v1 = vram("after child render")

# an image bake (AO) on the cube, through lib.bake
cube.select_set(True)
bpy.context.view_layer.objects.active = cube
bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.uv.smart_project(); bpy.ops.object.mode_set(mode="OBJECT")
t = time.time()
a = bake.bake_one(cube, [], "AO", 128, 16, 0.0, 0.0)
print(f"TEST image bake: shape {a.shape}, mean {a[..., 0].mean():.3f}, min {a[..., 0].min():.3f}  {time.time() - t:.1f} s")
v2 = vram("after child image bake")

t = time.time()
ao = bake.vertex_ao(cube, samples=16)
print(f"TEST vertex bake: {len(ao)} vertices, mean {ao.mean():.3f}, min {ao.min():.3f}  {time.time() - t:.1f} s")
v3 = vram("after child vertex bake")

# three bakes as separate children, then three in one turn (one child for all)
t = time.time()
for _ in range(3):
    bake.bake_one(cube, [], "AO", 128, 16, 0.0, 0.0)
t_sep = time.time() - t
t = time.time()
with gpulock.turn(label="(test turn)"):
    outs = [bake.bake_one(cube, [], "AO", 128, 16, 0.0, 0.0) for _ in range(3)]
    gpulock.render(label="(test turn still)")
t_turn = time.time() - t
same = all(np.allclose(o, a, atol=0.02) for o in outs)
print(f"TEST turn: 3 bakes separately {t_sep:.1f} s, 3 bakes + a still in one turn {t_turn:.1f} s, same result {same}")
v5 = vram("after a turn")
ok_turn = same and v5 < 100

# the old way, for comparison
os.environ["TTD_GPU_CHILD"] = "0"
gpulock.render(label="(test in-process)")
v4 = vram("after an in-process render (the old way)")
print("TEST RESULT", "PASS" if ok_still and ok_turn and max(v1, v2, v3) < 100 and 0.05 < a[..., 0].mean() < 1.0 else "FAIL")
