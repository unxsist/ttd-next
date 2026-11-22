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


# A symbol from the one-colour icon set (icons.bin) in a picture's corner, where a model alone cannot say it (the
# plan, 2026-11-22: raise and lower told apart at a glance). Charcoal ink on a soft ivory halo.
OVERLAY = {"pic_raise": "raise_land", "pic_lower": "lower_land"}
INK, HALO = "#3a2f26", "#f4efe4"


def icon_mask(name, out):
    import json
    names = json.load(open(os.path.join(REPO, "game", "Content", "Ui", "tokens.json")))["icons"]["names"]
    b = open(os.path.join(REPO, "game", "Content", "Ui", "icons.bin"), "rb").read()
    n, c, _ = struct.unpack("<III", b[4:16])
    px = zlib.decompress(b[16:])
    i = names.index(name)
    open(out, "wb").write(b"P5 %d %d 255\n" % (c, c) + px[i * c * c:(i + 1) * c * c])


FILL = 250   # a square picture's longer side after the crop: it fills its square (256), 3 px of air each side


def fill_square(path, w, tmp):
    """Crops a square picture to its opaque bounds (alpha over 6 %, so the faintest shadow halo does not count) and
    scales it so its longer side fills the square, centred. The plan: ours sat at about 70 % of the well
    beside the mock-up's. Side pictures are never cropped: they keep one scale and one baseline."""
    box = subprocess.run(["magick", path, "-alpha", "extract", "-threshold", "6%", "-format", "%@", "info:"],
                         check=True, capture_output=True, text=True).stdout.strip()
    out = os.path.join(tmp, "f.png")
    subprocess.run(["magick", path, "-crop", box, "+repage", "-resize", f"{FILL}x{FILL}", "-background", "none",
                    "-gravity", "center", "-extent", f"{w}x{w}", out], check=True)
    return out


def load_png(path, shape):
    import tempfile
    w, h = SIZES[shape]
    name = os.path.splitext(os.path.basename(path))[0]
    tmp = tempfile.mkdtemp()
    if shape == "sq":
        path = fill_square(path, w, tmp)
    if name in OVERLAY:
        m = os.path.join(tmp, "m.pgm")
        icon_mask(OVERLAY[name], m)
        s = w * 40 // 100
        out = os.path.join(tmp, "o.png")
        subprocess.run(["magick", path, "-resize", f"{w}x{h}!",
                        "(", m, "-resize", f"{s}x{s}", "-morphology", "dilate", "disk:5", "-blur", "0x2", "-background", HALO, "-alpha", "shape", ")",
                        "-geometry", "+6+4", "-composite",
                        "(", m, "-resize", f"{s}x{s}", "-background", INK, "-alpha", "shape", ")", "-geometry", "+6+4", "-composite", out], check=True)
        path = out
    # Brighter and more colourful than the render (a 58 px sign reads by its silhouette and its local colours; the
    # mock-up's pictures are bright and saturated): a gentle contrast round the middle and +18 % saturation,
    # on the colour only; the alpha is untouched.
    raw = subprocess.run(["magick", path, "-alpha", "on", "-resize", f"{w}x{h}!",
                          "-channel", "RGB", "-sigmoidal-contrast", "1.8x50%", "-modulate", "100,118,100", "+channel",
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
