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
for name in want:
    shape = shapes[name]
    w, h, px = pack.load_png(os.path.join(src, name + ".png"), shape, pack.shared_crop(src, name))
    nb = name.encode("ascii")
    z = zlib.compress(px, 9)
    entries[name] = struct.pack("<H", len(nb)) + nb + struct.pack("<HHfI", w, h, 0.0, len(z)) + z
    if name not in order:
        order.append(name)
blob = b"WBPC" + struct.pack("<II", ver, len(order)) + b"".join(entries[n] for n in order) + tail
open(pack.OUT, "wb").write(blob)
print(f"pictures.bin: {len(order)} pictures ({len(order) - count} new), {len(blob) // 1024} KB")
