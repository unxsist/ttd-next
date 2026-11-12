#!/usr/bin/env python3
"""Derived pictures for the interface prototype: everything in ui/prototype/img/ comes from here.

    python3 tools/ui/assets.py            build whatever has a source image
    python3 tools/ui/assets.py cursors    only the cursors

Sources are GPT image outputs under art/2d/ (kept in git). The outputs are small web-sized copies so the
prototype runs from index.html with no build step. Needs python3 and ImageMagick 7.

  world_1905.jpg, world_2040.jpg   the stand-in game view, 2560 x 1440
  live_goods_1905.jpg              a stand-in for a second camera following a train
  news_<year>.jpg                  Gazette pictures
  catalogue_<year>.jpg             three vehicle pictures stacked; the prototype shows one third at a time
  cursors/<name>.png, <name>@2x.png   cut from the magenta sheet: the magenta is un-mixed exactly (the cursors are
                                   only white and near-black, so alpha = 1 - (R - G) / (R - G of the background))
"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import icons as I  # noqa: E402

KIT = os.path.join(ROOT, "art", "2d", "ui", "kit")
IMG = os.path.join(ROOT, "ui", "prototype", "img")

PICTURES = [
    # source, output, ImageMagick arguments
    ("art/2d/keyart/hollowbrook_spring/keyart_hollowbrook_spring.png", "world_1905.jpg", ["-filter", "Lanczos", "-resize", "2560x1440^", "-gravity", "center", "-extent", "2560x1440", "-unsharp", "0x0.8+0.5+0.01", "-quality", "90"]),
    ("art/2d/ui/kit/world_2040/world_2040.png", "world_2040.jpg", ["-filter", "Lanczos", "-resize", "2560x1440^", "-gravity", "center", "-extent", "2560x1440", "-unsharp", "0x0.8+0.5+0.01", "-quality", "90"]),
    ("art/2d/ui/kit/live_goods_1905/live_goods_1905.png", "live_goods_1905.jpg", ["-resize", "640x", "-quality", "88"]),
    ("art/2d/ui/kit/news_1905/news_1905.png", "news_1905.jpg", ["-resize", "1080x", "-quality", "86"]),
    ("art/2d/ui/kit/news_1960/news_1960.png", "news_1960.jpg", ["-resize", "1080x", "-quality", "86"]),
    ("art/2d/ui/kit/news_2040/news_2040.png", "news_2040.jpg", ["-resize", "1080x", "-quality", "86"]),
    ("art/2d/ui/kit/catalogue_1905/catalogue_1905.png", "catalogue_1905.jpg", ["-resize", "960x", "-quality", "88"]),
    ("art/2d/ui/kit/catalogue_2040/catalogue_2040.png", "catalogue_2040.jpg", ["-resize", "960x", "-quality", "88"]),
]

# name, where the hot spot is: "tip" = top left corner of the shape, "centre", or (x, y) as fractions of the shape's box
CURSORS = [("arrow", "tip"), ("hand", (0.36, 0.04)), ("build", "centre"), ("remove", "tip"), ("why", "tip"), ("grab", "centre"), ("move", "centre"), ("no", "centre")]
ARROW_PX = 21      # height of the arrow at 1x; every cursor is scaled by the same factor
BOX = 32           # cursor image size at 1x


def pictures():
    os.makedirs(IMG, exist_ok=True)
    for src, out, args in PICTURES:
        src, out = os.path.join(ROOT, src), os.path.join(IMG, out)
        if not os.path.exists(src):
            print("skip %s (no source yet)" % os.path.basename(out))
            continue
        if os.path.exists(out) and os.path.getmtime(out) >= os.path.getmtime(src):
            continue
        I.run(["magick", src] + args + [out])
        print("%s %d KB" % (os.path.basename(out), os.path.getsize(out) // 1024))


def cursors():
    src = os.path.join(KIT, "cursors", "cursors.png")
    if not os.path.exists(src):
        return print("skip cursors (no sheet yet)")
    w, h = map(int, I.run(["magick", "identify", "-format", "%w %h", src]).stdout.split())
    rgb = I.run(["magick", src, "-alpha", "off", "-depth", "8", "rgb:-"]).stdout
    r, g = rgb[0::3], rgb[1::3]
    span = float(r[0] - g[0])                                   # R - G of the pure background
    binary = bytes(1 if (a - b) < span * 0.5 else 0 for a, b in zip(r, g))
    boxes, _ = I.find_icons(w, h, None, 2, 4, binary)
    scale = ARROW_PX / float(boxes[0][3] - boxes[0][1])
    os.makedirs(os.path.join(IMG, "cursors"), exist_ok=True)
    css = []
    for (name, hot), (x0, y0, x1, y1) in zip(CURSORS, boxes):
        x0, y0, x1, y1 = x0 - 2, y0 - 2, x1 + 2, y1 + 2
        cw, ch = x1 - x0, y1 - y0
        out = bytearray()
        for y in range(y0, y1):
            row = rgb[(y * w + x0) * 3:(y * w + x1) * 3]
            for i in range(0, len(row), 3):
                a = 1.0 - (row[i] - row[i + 1]) / span
                a = 0.0 if a < 0.06 else 1.0 if a > 0.94 else a
                v = min(255, int(row[i + 1] / a + 0.5)) if a > 0 else 0
                v = 255 if v > 232 else v
                out += bytes((v, v, v, int(a * 255 + 0.5)))
        sw, sh = cw * scale, ch * scale
        if hot == "tip":
            ox, oy, hx, hy = 1, 1, 2, 2
        else:
            ox, oy = (BOX - sw) / 2.0, (BOX - sh) / 2.0
            fx, fy = (0.5, 0.5) if hot == "centre" else hot
            hx, hy = int(round(ox + fx * sw)), int(round(oy + fy * sh))
        for mult, suffix in ((1, ""), (2, "@2x")):
            I.run(["magick", "-size", "%dx%d" % (cw, ch), "-depth", "8", "rgba:-", "-background", "none", "-filter", "Lanczos",
                   "-resize", "%.4f%%" % (scale * mult * 100), "-gravity", "NorthWest", "-splice", "%dx%d" % (round(ox * mult), round(oy * mult)),
                   "-extent", "%dx%d" % (BOX * mult, BOX * mult), "PNG32:" + os.path.join(IMG, "cursors", name + suffix + ".png")], input=bytes(out))
        css.append("  --cur-%s: url(../img/cursors/%s.png) %d %d;" % (name, name, hx, hy))
    with open(os.path.join(ROOT, "ui", "prototype", "css", "cursors.css"), "w") as f:
        f.write("/* Generated by tools/ui/assets.py cursors. Do not edit. Image and hot spot per cursor. */\n:root {\n" + "\n".join(css) + "\n}\n"
                "body { cursor: var(--cur-arrow), default; }\n"
                "button, [role=button], .click, .tab, .table tbody tr, .table th.sortable, .pill.click, .wlabel, .callout, .toast.click, .slider, .switch, .check, .car { cursor: var(--cur-hand), pointer; }\n"
                "input { cursor: text; }\n"
                ".win-title, .win-title .name { cursor: var(--cur-move), move; }\n"
                ".tool-on #world { cursor: var(--cur-build), crosshair; }\n"
                ".tool-on[data-tool=remove] #world { cursor: var(--cur-remove), crosshair; }\n"
                ".why-mode #world, .why-mode .wlabel { cursor: var(--cur-why), help; }\n"
                "#world:active { cursor: var(--cur-grab), grabbing; }\n"
                ".tool-on #world:active { cursor: var(--cur-build), crosshair; }\n"
                "[disabled] { cursor: var(--cur-no), not-allowed; }\n")
    print("cursors: %d, scale %.3f" % (len(boxes), scale))


if __name__ == "__main__":
    what = sys.argv[1] if len(sys.argv) > 1 else "all"
    if what in ("all", "pictures"):
        pictures()
    if what in ("all", "cursors"):
        cursors()
