#!/usr/bin/env python3
"""Appends new one-colour symbols to the icon set the game loads (art-icons, step 2a).

    tools/pictures/icons_add.py <sheet.png> <cols>x<rows> name[:size] name[:size] ... [--dry <out dir>]

The sheet is a GPT image (black lines on white, one symbol in the middle of each grid cell; see
art/2d/icons/n2_symbols/). Each cell's ink is cropped to its bounds, scaled so its longest side is `size` master px
(default 68; the existing set runs 45..78 in its 96 px cell), its line evened to the set's weight (about 6.5 px at
96, measured as the median run of ink across a line, corrected by a morphology dilate or erode at four times the
size), and centred in the 96 px cell. The masks are appended to game/Content/Ui/icons.bin (format in
Ui/WbUiCore.cpp, FWbUiIcons::Load: "WBIC", count, cell, raw size, zlib of one-byte masks by index) and their names
to the end of "icons"/"names" in game/Content/Ui/tokens.json, edited as text so nothing else in the file moves.
No existing index changes; a name already in the set is replaced in place (same index). --dry writes the masks as
PNGs only. Needs ImageMagick (magick); no Python packages.

Brought back in small from the old tools/ui/icons.py (removed in 7631e899): the ink threshold and the line weight.
"""
import json
import os
import struct
import subprocess
import sys
import tempfile
import zlib

REPO = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
UI = os.path.join(REPO, "game", "Content", "Ui")
CELL = 96
INK = 110          # ink threshold, as the old pipeline
STROKE = 6.5       # the set's line weight in master px (measured: pause 6, play 8, clock 7, lock 6, turn 8)
SUPER = 4          # work at four times the size, then filter down


def run(args, **kw):
    return subprocess.run(args, check=True, capture_output=True, **kw).stdout


def gray(path):
    w, h = map(int, run(["magick", "identify", "-format", "%w %h", path]).split())
    return w, h, run(["magick", path, "-alpha", "remove", "-alpha", "off", "-colorspace", "Gray", "-depth", "8", "gray:-"])


def median_run(w, h, g, ink_is_high=True):
    runs = []
    for y in range(h):
        r = 0
        row = g[y * w:(y + 1) * w]
        for v in row:
            on = v > 127 if ink_is_high else v < 128
            if on:
                r += 1
            elif r:
                runs.append(r)
                r = 0
    runs.sort()
    return runs[len(runs) // 2] if runs else 0


def cut(sheet, cols, rows, idx, size, tmp):
    W, H, g = gray(sheet)
    cw, ch = W // cols, H // rows
    cx, cy = (idx % cols) * cw, (idx // cols) * ch
    # the ink's bounds inside the cell (dark on light)
    xs, ys = [], []
    for y in range(cy + 4, cy + ch - 4):
        row = g[y * W + cx + 4:y * W + cx + cw - 4]
        for i, v in enumerate(row):
            if v < 255 - INK:
                xs.append(cx + 4 + i)
                ys.append(y)
    if not xs:
        raise SystemExit(f"cell {idx}: no ink")
    x0, x1, y0, y1 = min(xs), max(xs), min(ys), max(ys)
    big = size * SUPER
    a = os.path.join(tmp, f"a{idx}.png")
    # ink as white on black, the longest side scaled to size x SUPER, made binary
    run(["magick", sheet, "-alpha", "remove", "-alpha", "off", "-colorspace", "Gray", "-crop", f"{x1 - x0 + 1}x{y1 - y0 + 1}+{x0}+{y0}", "+repage",
         "-negate", "-resize", f"{big}x{big}", "-threshold", "50%", a])
    w, h, gb = gray(a)
    s = median_run(w, h, gb)
    want = STROKE * SUPER
    d = int(round((want - s) / 2))
    if d > 0:
        run(["magick", a, "-morphology", "Dilate", f"Disk:{d}", a])
    elif d < 0:
        run(["magick", a, "-morphology", "Erode", f"Disk:{-d}", a])
    b = os.path.join(tmp, f"b{idx}.png")
    pad = CELL * SUPER
    run(["magick", a, "-background", "black", "-gravity", "center", "-extent", f"{pad}x{pad}", "-filter", "box", "-resize", f"{CELL}x{CELL}", "-depth", "8", b])
    w2, h2, m = gray(b)
    assert (w2, h2) == (CELL, CELL)
    return m, s / SUPER, (x1 - x0 + 1, y1 - y0 + 1)


def main():
    args = [a for a in sys.argv[1:]]
    dry = None
    if "--dry" in args:
        i = args.index("--dry")
        dry = args[i + 1]
        del args[i:i + 2]
    sheet, grid = args[0], args[1]
    cols, rows = map(int, grid.split("x"))
    specs = []
    for a in args[2:]:
        n, _, sz = a.partition(":")
        specs.append((n, int(sz) if sz else 68))
    tmp = tempfile.mkdtemp()
    masks = []
    for idx, (name, size) in enumerate(specs):
        if name in ("-", "skip"):
            continue
        m, s, bounds = cut(sheet, cols, rows, idx, size, tmp)
        print(f"{name}: cell {idx}, ink {bounds[0]}x{bounds[1]} px on the sheet, line {s:.1f} -> {STROKE} master px, size {size}")
        masks.append((name, m))
    if dry:
        os.makedirs(dry, exist_ok=True)
        for name, m in masks:
            run(["magick", "-size", f"{CELL}x{CELL}", "-depth", "8", "gray:-", os.path.join(dry, name + ".png")], input=m)
        return
    # icons.bin: append (or replace in place)
    path = os.path.join(UI, "icons.bin")
    b = open(path, "rb").read()
    assert b[:4] == b"WBIC"
    count, cell, raw = struct.unpack("<III", b[4:16])
    assert cell == CELL
    px = bytearray(zlib.decompress(b[16:]))
    assert len(px) == raw == count * cell * cell
    tpath = os.path.join(UI, "tokens.json")
    text = open(tpath, encoding="utf-8").read()
    names = json.loads(text)["icons"]["names"]
    assert len(names) == count, (len(names), count)
    new = []
    for name, m in masks:
        if name in names:
            i = names.index(name)
            px[i * cell * cell:(i + 1) * cell * cell] = m
            print(f"{name}: replaced at index {i}")
        else:
            px += m
            new.append(name)
            print(f"{name}: appended at index {count + len(new) - 1}")
    count2 = count + len(new)
    out = b"WBIC" + struct.pack("<III", count2, cell, len(px)) + zlib.compress(bytes(px), 9)
    # tokens.json: the new names after the last one in "icons"/"names", as text
    if new:
        last = names[-1]
        anchor = f'   "{last}"\n  ],\n  "alias"'
        assert text.count(anchor) == 1, "cannot find the end of icons/names in tokens.json"
        text = text.replace(anchor, f'   "{last}",\n' + ",\n".join(f'   "{n}"' for n in new) + '\n  ],\n  "alias"')
        assert json.loads(text)["icons"]["names"][-len(new):] == new
        open(tpath, "w", encoding="utf-8").write(text)
    open(path, "wb").write(out)
    print(f"icons.bin: {count} -> {count2} icons; tokens.json names {len(names)} -> {len(names) + len(new)}")


if __name__ == "__main__":
    main()
