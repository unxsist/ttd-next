#!/usr/bin/env python3
"""Packs the picture masters into game/Content/Ui/pictures.bin (format: WbUiCore.cpp, "art-icons: model pictures").

    tools/pictures/pack.py <dir with <name>.png> [--placeholder]

Reads tools/pictures/names.txt for the names, shapes and aliases (after the pictures: u32 count, then per alias
u16 length + name, u16 length + picture). Each <name>.png must be RGBA at its shape's master size
(sq 256 x 256, side 256 x 144). --placeholder writes a plain tinted tile per name instead (no PNGs needed): the
contract's stand-in until the real pictures land. Needs ImageMagick (magick) only; no Python packages.
"""
import os, struct, subprocess, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))
OUT = os.path.join(REPO, "game", "Content", "Ui", "pictures.bin")
SIZES = {"sq": (256, 256), "side": (256, 144)}
TINT = {"tool": (150, 130, 105), "works": (150, 100, 70), "veh": (70, 95, 75), "good": (170, 125, 70),
        "place": (120, 105, 140), "node": (60, 120, 120)}


def names():
    out = []
    for line in open(os.path.join(HERE, "names.txt")):
        line = line.split("#")[0].split()
        if line and line[0] != "alias":
            out.append((line[0], line[1], line[2]))
    return out


def aliases():
    out = []
    for line in open(os.path.join(HERE, "names.txt")):
        line = line.split("#")[0].split()
        if line and line[0] == "alias":
            out.append((line[1], line[2]))
    return out


def placeholder(shape, group):
    w, h = SIZES[shape]
    r, g, b = TINT[group]
    px = bytearray(w * h * 4)
    m = 10  # a plain tile with a margin, so its bounds read
    for y in range(h):
        for x in range(w):
            if m <= x < w - m and m <= y < h - m:
                i = (y * w + x) * 4
                px[i:i + 4] = bytes((r, g, b, 255))
    return w, h, bytes(px)


def load_png(path, shape):
    w, h = SIZES[shape]
    # A little more contrast and colour than the render (small pictures read by their silhouette and their colours):
    # an S-curve and +12 % saturation on the colour only; the alpha is untouched.
    raw = subprocess.run(["magick", path, "-alpha", "on", "-resize", f"{w}x{h}!",
                          "-channel", "RGB", "-sigmoidal-contrast", "3.2x45%", "-modulate", "100,112,100", "+channel",
                          "-depth", "8", "RGBA:-"],
                         check=True, capture_output=True).stdout
    assert len(raw) == w * h * 4, path
    return w, h, raw


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    ph = "--placeholder" in sys.argv
    src = args[0] if args else None
    entries, missing = [], []
    for name, shape, group in names():
        path = os.path.join(src, name + ".png") if src else None
        if path and os.path.exists(path):
            w, h, px = load_png(path, shape)
        elif ph or not src:
            w, h, px = placeholder(shape, group)
            missing.append(name)
        else:
            w, h, px = placeholder(shape, group)
            missing.append(name)
        metres = 8.0 if shape == "side" else 0.0
        nb = name.encode("ascii")
        z = zlib.compress(px, 9)
        entries.append(struct.pack("<H", len(nb)) + nb + struct.pack("<HHfI", w, h, metres, len(z)) + z)
    known = {n for n, _, _ in names()}
    al = b""
    pairs = [(a, t) for a, t in aliases() if t in known]
    for a, t in pairs:
        al += struct.pack("<H", len(a)) + a.encode("ascii") + struct.pack("<H", len(t)) + t.encode("ascii")
    blob = b"WBPC" + struct.pack("<II", 1, len(entries)) + b"".join(entries) + struct.pack("<I", len(pairs)) + al
    open(OUT, "wb").write(blob)
    print(f"pictures.bin: {len(entries)} pictures, {len(blob) // 1024} KB; placeholders: {len(missing)}")
    if missing:
        print("  placeholder: " + " ".join(missing))


if __name__ == "__main__":
    main()
