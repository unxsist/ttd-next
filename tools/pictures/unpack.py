#!/usr/bin/env python3
"""Writes every picture of game/Content/Ui/pictures.bin as <name>.png into a folder (what ships, for review sheets).
    tools/pictures/unpack.py <out dir>
"""
import os, struct, subprocess, sys, zlib

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
out = sys.argv[1]
os.makedirs(out, exist_ok=True)
b = open(os.path.join(REPO, "game", "Content", "Ui", "pictures.bin"), "rb").read()
assert b[:4] == b"WBPC"
_, count = struct.unpack("<II", b[4:12])
at = 12
for _ in range(count):
    (n,) = struct.unpack("<H", b[at:at + 2]); at += 2
    name = b[at:at + n].decode("ascii"); at += n
    w, h, _m, z = struct.unpack("<HHfI", b[at:at + 12]); at += 12
    raw = zlib.decompress(b[at:at + z]); at += z
    subprocess.run(["magick", "-size", f"{w}x{h}", "-depth", "8", "RGBA:-", os.path.join(out, name + ".png")], input=raw, check=True)
print(count, "pictures in", out)
