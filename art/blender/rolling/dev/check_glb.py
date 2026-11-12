"""Reads back what is really in the exported .glb files: slots, colour factors, vertex colours, bounds.

    tools/buildpc/bl.sh rolling art/blender/rolling/dev/check_glb.py [-- id ...]
"""
import glob
import json
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
for p in (os.path.join(HERE, "..", ".."), os.path.join(HERE, "..")):
    sys.path.insert(0, p)
from ttd import wb  # noqa: E402
import standards as S  # noqa: E402

want = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
bad = 0
for path in sorted(glob.glob(os.path.join(wb.export_dir(), "rolling", "*.glb"))):
    name = os.path.splitext(os.path.basename(path))[0]
    if want and name not in want:
        continue
    with open(path, "rb") as f:
        f.read(12)
        n, _ = struct.unpack("<I4s", f.read(8))
        g = json.loads(f.read(n))
    attrs = sorted({a for m in g["meshes"] for p in m["primitives"] for a in p["attributes"]})
    line = [f"{name}: {os.path.getsize(path) / 1e6:.2f} MB, attributes {attrs}, textures {len(g.get('textures', []))}"]
    for m in g.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        col = pbr.get("baseColorFactor", [1, 1, 1, 1])
        want_col, want_r, want_m = S.MATERIALS.get(m["name"], ((1, 1, 1), 0.5, 0.0))
        ok = all(abs(a - b) < 0.01 for a, b in zip(col[:3], want_col)) and abs(pbr.get("roughnessFactor", 1.0) - want_r) < 0.01 and abs(pbr.get("metallicFactor", 1.0) - want_m) < 0.01
        if not ok:
            bad += 1
            line.append(f"   MISMATCH {m['name']}: colour {[round(c, 3) for c in col]} rough {pbr.get('roughnessFactor', 1.0)} metal {pbr.get('metallicFactor', 1.0)}, expected {want_col} {want_r} {want_m}")
        if "emissiveFactor" in m:
            line.append(f"   {m['name']}: emissive {m['emissiveFactor']}")
    if "COLOR_0" not in attrs:
        bad += 1
        line.append("   NO COLOR_0")
    print("\n".join(line))
print(f"CHECK_GLB: {'OK' if not bad else str(bad) + ' problem(s)'}")
