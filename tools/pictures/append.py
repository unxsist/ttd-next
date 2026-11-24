#!/usr/bin/env python3
"""Adds or replaces pictures in game/Content/Ui/pictures.bin without repacking the rest (n4-stock, 2026-11-23).

    tools/pictures/append.py <dir with <name>.png> name [name ...]

pack.py rebuilds the whole atlas from a folder of every master; the masters of earlier runs live on other machines,
and an unpacked atlas cannot be packed again (pack.py would crop and colour each picture a second time). This keeps
every entry and alias of the atlas byte for byte and puts the named pictures in, processed exactly as pack.py does
(the names must be in names.txt). Piles of one good share the crop of the largest (pack.shared_crop).
"""
import os, struct, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pack  # noqa: E402

src, want = sys.argv[1], sys.argv[2:]
shapes = {n: sh for n, sh, _ in pack.names()}
b = open(pack.OUT, "rb").read()
assert b[:4] == b"WBPC"
ver, count = struct.unpack("<II", b[4:12])
at, entries, order = 12, {}, []
for _ in range(count):
    (n,) = struct.unpack("<H", b[at:at + 2])
    name = b[at + 2:at + 2 + n].decode("ascii")
    w, h, _m, z = struct.unpack("<HHfI", b[at + 2 + n:at + 14 + n])
    end = at + 14 + n + z
    entries[name] = b[at:end]
    order.append(name)
    at = end
tail = b[at:]                      # the aliases, as they were
# n5-camp: a frame loop's still and its frames share one crop (the union of their bounds, as pack.py makes it); a
# still named here whose frames are in the folder takes that crop and its frames <of>~0 .. ~7 are put in too
crop, frames = {}, []
for name, kind, of in pack.loops():
    if name not in want and of not in want:
        continue
    files = [os.path.join(src, f"{of}~{k}.png") for k in range(pack.FRAMES)]
    if not all(os.path.exists(f) for f in files) or not os.path.exists(os.path.join(src, of + ".png")):
        continue
    if of not in crop:
        bs = [pack.bounds(f) for f in files + [os.path.join(src, of + ".png")]]
        crop[of] = (min(q[0] for q in bs), min(q[1] for q in bs), max(q[2] for q in bs), max(q[3] for q in bs))
        frames += [(f"{of}~{k}", files[k], crop[of]) for k in range(pack.FRAMES)]
    crop[name] = crop[of]
for name in want:
    shape = shapes[name]
    w, h, px = pack.load_png(os.path.join(src, name + ".png"), shape, crop.get(name) or pack.shared_crop(src, name))
    nb = name.encode("ascii")
    z = zlib.compress(px, 9)
    entries[name] = struct.pack("<H", len(nb)) + nb + struct.pack("<HHfI", w, h, 0.0, len(z)) + z
    if name not in order:
        order.append(name)
for name, path, box in frames:
    if name not in order:
        # s3-art: a new picture's "loop" frames are added (a loop needs no mark and no alias); "once" still needs pack.py
        kind = next((k for n, k, o in pack.loops() if f"{o}~" in name and n == o), None)
        if kind != "loop":
            sys.exit(f"{name}: a frame the atlas does not have yet (its aliases and marks need pack.py)")
        order.append(name)
    w, h, px = pack.load_png(path, "sq", box, (pack.FRAME_PX, pack.FRAME_PX))
    nb = name.encode("ascii")
    z = zlib.compress(px, 9)
    entries[name] = struct.pack("<H", len(nb)) + nb + struct.pack("<HHfI", w, h, 0.0, len(z)) + z
    print("frame", name)
# s3-art (2026-11-24): aliases named in names.txt that the atlas does not have yet are added after the old ones (whose
# bytes stay as they were), when their picture is in the atlas; nothing else of the tail changes
(na,) = struct.unpack("<I", tail[:4])
at2, have = 4, set()
for _ in range(na):
    (n1,) = struct.unpack("<H", tail[at2:at2 + 2])
    have.add(tail[at2 + 2:at2 + 2 + n1].decode("ascii"))
    at2 += 2 + n1
    (n2,) = struct.unpack("<H", tail[at2:at2 + 2])
    at2 += 2 + n2
new = [(al, t) for al, t in pack.aliases() if al not in have and t in order and al not in order]
if new:
    extra = b"".join(struct.pack("<H", len(al)) + al.encode("ascii") + struct.pack("<H", len(t)) + t.encode("ascii") for al, t in new)
    tail = struct.pack("<I", na + len(new)) + tail[4:at2] + extra + tail[at2:]
    print("aliases added:", " ".join(f"{al}>{t}" for al, t in new))
blob = b"WBPC" + struct.pack("<II", ver, len(order)) + b"".join(entries[n] for n in order) + tail
open(pack.OUT, "wb").write(blob)
print(f"pictures.bin: {len(order)} pictures ({len(order) - count} new), {len(blob) // 1024} KB")
