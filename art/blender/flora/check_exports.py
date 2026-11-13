"""Reads back what is really in the flora .glb files on the build PC: triangles, vertex attributes, materials and their alpha mode.

    tools/buildpc/bl.sh flora art/blender/flora/check_exports.py
"""
import glob
import json
import os
import struct
import time

d = os.path.join(os.environ.get("TTD_EXPORT", r"C:\ttd\export"), "nature")
rows = []
for p in sorted(glob.glob(os.path.join(d, "*.glb"))):
    with open(p, "rb") as f:
        f.read(12)
        n, _typ = struct.unpack("<I4s", f.read(8))
        j = json.loads(f.read(n))
    prims = [pr for m in j.get("meshes", []) for pr in m["primitives"]]
    tris = sum(j["accessors"][pr["indices"]]["count"] // 3 for pr in prims)
    attrs = sorted(set(a for pr in prims for a in pr["attributes"]))
    mats = [f'{m["name"]}:{m.get("alphaMode", "OPAQUE")}{":2s" if m.get("doubleSided") else ""}' for m in j.get("materials", [])]
    age = (time.time() - os.path.getmtime(p)) / 60.0
    rows.append((os.path.basename(p), tris, len(j.get("images", [])), os.path.getsize(p) / 1e6, age, attrs, mats))
for r in rows:
    print(f"glb {r[0]:28s} {r[1]:7d} tris  {r[2]} img  {r[3]:6.1f} MB  {r[4]:6.0f} min old  {' '.join(a[:3] + a[-1] if a.startswith(('TEX', 'COL')) else a[:3] for a in r[5])}  {' '.join(r[6])}")
print(f"glb total: {len(rows)} files, {sum(r[3] for r in rows):.0f} MB")
