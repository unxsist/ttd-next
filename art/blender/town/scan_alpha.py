"""Which exported assets carry vertex alpha that the master material would read as a paint code (bytes 15..239 on a slot the
asset masters draw: not foliage_, glass_ or emit_)? Paint codes are only meant where vg.Geo.paint put them; anything else
would be repainted by mistake. Pure Python on the .glb files (no scene, no GPU).

    tools/buildpc/bl.sh town art/blender/town/scan_alpha.py
Writes art/out/town/scan_alpha.json and prints the assets with stray codes.
"""
import glob
import json
import os
import struct

EXPORT = os.environ.get("TTD_EXPORT", r"C:\ttd\export")
OUT = os.path.join(os.environ.get("TTD_OUT", "."), "scan_alpha.json")
SKIP = ("foliage_", "glass_", "emit_")


def scan(path):
    b = open(path, "rb").read()
    n = struct.unpack_from("<I", b, 12)[0]
    j = json.loads(b[20:20 + n])
    off = 20 + n
    bn = struct.unpack_from("<I", b, off)[0]
    binb = b[off + 8:off + 8 + bn]
    mats = [m.get("name", "") for m in j.get("materials", [])]
    found = {}
    for mesh in j.get("meshes", []):
        for prim in mesh.get("primitives", []):
            at = prim.get("attributes", {})
            if "COLOR_0" not in at:
                continue
            mname = mats[prim["material"]] if "material" in prim and prim["material"] < len(mats) else ""
            if mname.startswith(SKIP):
                continue
            acc = j["accessors"][at["COLOR_0"]]
            if acc["type"] != "VEC4":
                continue
            bv = j["bufferViews"][acc["bufferView"]]
            o = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
            ct = acc["componentType"]
            size = {5121: 1, 5123: 2, 5126: 4}[ct]
            stride = bv.get("byteStride", 4 * size)
            fmt = {5121: "<B", 5123: "<H", 5126: "<f"}[ct]
            hits = 0
            for i in range(acc["count"]):
                v = struct.unpack_from(fmt, binb, o + i * stride + 3 * size)[0]
                byte = v if ct == 5121 else (round(v / 257.0) if ct == 5123 else round(v * 255.0))
                if 8 <= byte <= 247:
                    hits += 1
                    if BYTES is not None:
                        BYTES.setdefault(mname, set()).add(byte)
            if hits:
                found[mname] = found.get(mname, 0) + hits
    return found


BYTES = None


def main():
    global BYTES
    import sys
    ids = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    if ids:                      # the bytes per slot of these assets: scan_alpha.py -- house_1930_semi_a ...
        for aid in ids:
            BYTES = {}
            for p in glob.glob(os.path.join(EXPORT, "*", aid + ".glb")):
                scan(p)
            print("scan_alpha:", aid, {k: sorted(v) for k, v in sorted(BYTES.items())})
        return
    rep = {}
    for p in sorted(glob.glob(os.path.join(EXPORT, "*", "*.glb"))):
        try:
            f = scan(p)
        except Exception as e:  # noqa: BLE001
            f = {"_error": str(e)}
        if f:
            side = os.path.splitext(p)[0] + ".json"
            made = ""
            try:
                with open(side) as fh:
                    sd = json.load(fh)
                made = sd.get("made_by", "") + (" paint" if sd.get("paint") else "")
            except Exception:  # noqa: BLE001
                pass
            rep[os.path.relpath(p, EXPORT)] = {"made_by": made, "slots": f}
    with open(OUT, "w") as fh:
        json.dump(rep, fh, indent=1)
    stray = {k: v for k, v in rep.items() if "paint" not in v["made_by"]}
    print(f"scan_alpha: {len(rep)} assets with paint-range alpha, {len(stray)} without a paint sidecar:")
    for k, v in stray.items():
        print("  STRAY", k, v["made_by"], v["slots"])


main()
