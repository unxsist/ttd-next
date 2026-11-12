#!/usr/bin/env python3
"""The interface icon pipeline: GPT image sheets in, tintable single-colour icons out.

    python3 tools/ui/icons.py slice [sheet ...]   cut the sheets into icons, clean them up, write alpha masks
    python3 tools/ui/icons.py css                 write ui/prototype/css/icons.css and js/icons.js from the masks
    python3 tools/ui/icons.py tint NAME '#RRGGBB' [size] [out.png]   one icon as a flat-colour PNG (for documents)
    python3 tools/ui/icons.py preview             screenshot ui/prototype/kit.html (every icon at 20 and 24 px, both themes)
    python3 tools/ui/icons.py all                 slice, css, preview

Needs python3 and ImageMagick 7 (`magick`); `preview` also needs `chromium`. No Python packages.

How a sheet becomes icons
  1. The sheet (black lines on white, a 6 x 4 grid, see tools/ui/icon_specs.py) is read as an ink map.
  2. Rows and columns are found from the gaps between icons, not from the nominal grid, so a sheet that is a few
     pixels off still cuts cleanly. Parts of one icon separated by a gap (pause bars, three chevrons) are merged
     back by joining the narrowest gaps until 6 x 4 icons remain.
  3. Every sheet is scaled by the same factor, taken from the reference sheet (REFERENCE), so the family keeps
     the size relations it was drawn with (a close cross stays smaller than a locomotive). The line weight of
     each sheet is measured (the most common run of ink across a line) and its lines are thickened or thinned
     to one target weight, so sheets generated on different days still match.
  4. Each icon is written as a white image whose alpha channel is the ink: MASTER px for the engine
     (art/out/ui/icons/master/, not in git) and SMALL px for the prototype, embedded in icons.css as CSS masks.
     The colour of an icon is always applied where it is used (currentColor in CSS, a tint in the engine).
"""
import base64
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import icon_specs as S  # noqa: E402

KIT = os.path.join(ROOT, "art", "2d", "ui", "kit")
OUT = os.path.join(ROOT, "art", "out", "ui", "icons")
PROTO = os.path.join(ROOT, "ui", "prototype")

MASTER = 96            # master mask size in px (4x the 24 px reference size)
SMALL = 48             # mask size embedded in the prototype (2x the 24 px reference size)
REFERENCE = "a_tools"  # the sheet that sets the scale of the whole family
BODY = 76              # the median icon of the reference sheet is this many master px on its longest side
LIMIT = 88             # no icon is larger than this in the master (4 px of air on each side)
STROKE = 5.6           # target line weight in master px (1.4 px at 24, 1.2 px at 20)
INK = 110              # ink threshold (0..255) used for finding icons and measuring lines


def run(args, **kw):
    return subprocess.run(args, check=True, capture_output=True, **kw)


def read_ink(path):
    """The sheet as (width, height, ink bytes) with 0 = background and 255 = full ink, whatever the polarity."""
    w, h = map(int, run(["magick", "identify", "-format", "%w %h", path]).stdout.split())
    g = run(["magick", path, "-alpha", "off", "-colorspace", "Gray", "-depth", "8", "gray:-"]).stdout
    border = g[:w] + g[-w:] + g[::w] + g[w - 1::w]
    light = sorted(border)[len(border) // 2] > 127
    if light:
        g = g.translate(bytes(255 - i for i in range(256)))
    return w, h, g, light


def runs(flags):
    out, start = [], None
    for i, f in enumerate(flags):
        if f and start is None:
            start = i
        elif not f and start is not None:
            out.append([start, i])
            start = None
    if start is not None:
        out.append([start, len(flags)])
    return out


def merge_to(bands, n):
    """Join the bands separated by the narrowest gaps until n remain."""
    bands = [b[:] for b in bands]
    while len(bands) > n:
        gaps = [bands[i + 1][0] - bands[i][1] for i in range(len(bands) - 1)]
        i = gaps.index(min(gaps))
        bands[i][1] = bands[i + 1][1]
        del bands[i + 1]
    return bands


def find_icons(w, h, ink, n_rows=None, n_cols=None, binary=None):
    """Bounding boxes (x0, y0, x1, y1) of the icons in reading order."""
    n_rows, n_cols = n_rows or S.ROWS, n_cols or S.COLS
    if binary is None:
        binary = ink.translate(bytes(1 if i > INK else 0 for i in range(256)))
    one = b"\x01"
    rows = merge_to(runs([one in binary[y * w:(y + 1) * w] for y in range(h)]), n_rows)
    if len(rows) != n_rows:
        raise SystemExit("found %d rows of icons, expected %d" % (len(rows), n_rows))
    boxes = []
    for y0, y1 in rows:
        cols = merge_to(runs([one in binary[y0 * w + x:y1 * w:w] for x in range(w)]), n_cols)
        if len(cols) != n_cols:
            raise SystemExit("found %d icons in a row, expected %d" % (len(cols), n_cols))
        for x0, x1 in cols:
            ys = [y for y in range(y0, y1) if one in binary[y * w + x0:y * w + x1]]
            boxes.append((x0, ys[0], x1, ys[-1] + 1))
    return boxes, binary


def line_weight(w, h, binary):
    """The most common short run of ink, across and down: the stroke width of the sheet in px."""
    hist = {}
    pat = re.compile(b"\x01+")
    for y in range(0, h, 2):
        for m in pat.finditer(binary, y * w, (y + 1) * w):
            n = m.end() - m.start()
            hist[n] = hist.get(n, 0) + 1
    for x in range(0, w, 2):
        for m in pat.finditer(binary[x::w]):
            n = m.end() - m.start()
            hist[n] = hist.get(n, 0) + 1
    best = max((n for n in hist if 2 <= n <= 40), key=lambda n: hist.get(n - 1, 0) + hist[n] + hist.get(n + 1, 0))
    near = [(n, hist.get(n, 0)) for n in (best - 1, best, best + 1)]
    return sum(n * c for n, c in near) / float(sum(c for _, c in near))


def median_size(sheet):
    w, h, ink, _ = read_ink(os.path.join(KIT, "icons_" + sheet, "icons_%s.png" % sheet))
    sizes = sorted(max(x1 - x0, y1 - y0) for x0, y0, x1, y1 in find_icons(w, h, ink)[0])
    return (sizes[len(sizes) // 2 - 1] + sizes[len(sizes) // 2]) / 2.0


def slice_sheet(sheet, scale):
    names = [n for n, _ in S.SHEETS[sheet]]
    src = os.path.join(KIT, "icons_" + sheet, "icons_%s.png" % sheet)
    if not os.path.exists(src):
        print("%-12s no sheet yet (%s)" % (sheet, os.path.relpath(src, ROOT)))
        return False
    w, h, ink, light = read_ink(src)
    boxes, binary = find_icons(w, h, ink)
    stroke = line_weight(w, h, binary)
    grow = (STROKE / scale - stroke) / 2.0          # px to add on each side of every line, in sheet px
    os.makedirs(os.path.join(OUT, "master"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "small"), exist_ok=True)
    notes = []
    for name, (x0, y0, x1, y1) in zip(names, boxes):
        pad = int(abs(grow)) + 6
        cw, ch = x1 - x0 + 2 * pad, y1 - y0 + 2 * pad
        s = scale
        longest = (max(x1 - x0, y1 - y0) + 2 * max(grow, 0)) * scale
        if longest > LIMIT:
            s = scale * LIMIT / longest
            notes.append("%s fitted (%.0f px)" % (name, longest))
        cmd = ["magick", src, "-alpha", "off", "-colorspace", "Gray"]
        if light:
            cmd += ["-negate"]
        cmd += ["-crop", "%dx%d+%d+%d" % (x1 - x0, y1 - y0, x0, y0), "+repage", "-level", "12%,88%",
                "-bordercolor", "black", "-border", str(pad)]
        if grow >= 0.3:
            cmd += ["-morphology", "Dilate", "Disk:%.2f" % (grow + 0.5)]
        elif grow <= -0.3:
            cmd += ["-morphology", "Erode", "Disk:%.2f" % (-grow + 0.5)]
        cmd += ["-filter", "Lanczos", "-resize", "%.3f%%" % (s * 100), "-gravity", "center", "-background", "black",
                "-extent", "%dx%d" % (MASTER, MASTER), "-write", "mpr:a", "+delete",
                "-size", "%dx%d" % (MASTER, MASTER), "xc:white", "mpr:a", "-alpha", "off", "-compose", "CopyOpacity",
                "-composite", "-define", "png:color-type=4", os.path.join(OUT, "master", name + ".png")]
        run(cmd)
        run(["magick", os.path.join(OUT, "master", name + ".png"), "-filter", "Lanczos", "-resize", "%dx%d" % (SMALL, SMALL),
             "-define", "png:color-type=4", "-define", "png:compression-level=9", os.path.join(OUT, "small", name + ".png")])
    print("%-12s %d icons, line %.1f px, scale %.3f, %s lines by %.1f px%s" % (
        sheet, len(names), stroke, scale, "thicken" if grow >= 0 else "thin", abs(grow),
        "; " + ", ".join(notes) if notes else ""))
    return True


def slice_marks(src, names, n_rows, n_cols, fit=LIMIT):
    """Solid marks (the company logo candidates): each one cut out and fitted to the box, no line-weight change."""
    w, h, ink, light = read_ink(src)
    boxes, _ = find_icons(w, h, ink, n_rows, n_cols)
    os.makedirs(os.path.join(OUT, "master"), exist_ok=True)
    os.makedirs(os.path.join(OUT, "small"), exist_ok=True)
    for name, (x0, y0, x1, y1) in zip(names, boxes):
        cmd = ["magick", src, "-alpha", "off", "-colorspace", "Gray"] + (["-negate"] if light else [])
        cmd += ["-crop", "%dx%d+%d+%d" % (x1 - x0, y1 - y0, x0, y0), "+repage", "-level", "12%,88%", "-filter", "Lanczos",
                "-resize", "%dx%d" % (fit, fit), "-gravity", "center", "-background", "black", "-extent", "%dx%d" % (MASTER, MASTER),
                "-write", "mpr:a", "+delete", "-size", "%dx%d" % (MASTER, MASTER), "xc:white", "mpr:a", "-alpha", "off",
                "-compose", "CopyOpacity", "-composite", "-define", "png:color-type=4", os.path.join(OUT, "master", name + ".png")]
        run(cmd)
        run(["magick", os.path.join(OUT, "master", name + ".png"), "-filter", "Lanczos", "-resize", "%dx%d" % (SMALL, SMALL),
             "-define", "png:color-type=4", "-define", "png:compression-level=9", os.path.join(OUT, "small", name + ".png")])
    print("%-12s %d marks" % (os.path.basename(src), len(names)))


LOGO = "logo_3"        # the mark used as the company logo (see docs/ui/review/README.md for the four candidates)
LOGOS = ["logo_1", "logo_2", "logo_3", "logo_4"]


def all_names():
    return [n for sheet in S.SHEETS for n, _ in S.SHEETS[sheet]]


def write_css():
    names = [n for n in all_names() + LOGOS if os.path.exists(os.path.join(OUT, "small", n + ".png"))]
    lines = [
        "/* Generated by tools/ui/icons.py css. Do not edit. One alpha mask per icon; the colour comes from currentColor. */",
        ".i{display:inline-block;flex:none;width:var(--icon,20px);height:var(--icon,20px);background-color:currentColor;"
        "-webkit-mask:var(--m) center/contain no-repeat;mask:var(--m) center/contain no-repeat;vertical-align:middle}",
    ]
    for n in names:
        with open(os.path.join(OUT, "small", n + ".png"), "rb") as f:
            b64 = base64.b64encode(f.read()).decode()
        lines.append(".i-%s{--m:url(data:image/png;base64,%s)}" % (n, b64))
    if LOGO in names:      # the chosen company mark, also under the plain name "logo"
        lines += [l.replace(".i-%s{" % LOGO, ".i-logo{") for l in lines if l.startswith(".i-%s{" % LOGO)]
    with open(os.path.join(PROTO, "css", "icons.css"), "w") as f:
        f.write("\n".join(lines) + "\n")
    groups = ['  ["logo", %s]' % str([n for n in LOGOS if n in names]).replace("'", '"')]
    for sheet, icons in S.SHEETS.items():
        have = [n for n, _ in icons if n in names]
        groups.append('  ["%s", %s]' % (sheet, str(have).replace("'", '"')))
    with open(os.path.join(PROTO, "js", "icons.js"), "w") as f:
        f.write("// Generated by tools/ui/icons.py css. Do not edit.\nwindow.ICON_HAS_LOGO = %s;\nwindow.ICON_SHEETS = [\n" % ("true" if LOGO in names else "false")
                + ",\n".join(groups) + "\n];\n")
    print("icons.css: %d icons, %d KB" % (len(names), os.path.getsize(os.path.join(PROTO, "css", "icons.css")) // 1024))


def tint(name, colour, size=24, out=None):
    out = out or os.path.join(OUT, "%s_%s_%d.png" % (name, colour.strip("#"), int(size)))
    run(["magick", os.path.join(OUT, "master", name + ".png"), "-fill", colour, "-colorize", "100",
         "-filter", "Lanczos", "-resize", "%dx%d" % (int(size), int(size)), out])
    print(os.path.relpath(out, ROOT))


def preview():
    os.makedirs(os.path.join(ROOT, "art", "out", "ui"), exist_ok=True)
    for theme in ("dark", "light"):
        out = os.path.join(ROOT, "art", "out", "ui", "icons_%s.png" % theme)
        run(["chromium", "--headless", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
             "--window-size=1500,1000", "--virtual-time-budget=2000", "--screenshot=" + out,
             "file://" + os.path.join(PROTO, "kit.html") + "?theme=" + theme])
        print(os.path.relpath(out, ROOT))


def main():
    cmd = sys.argv[1] if len(sys.argv) > 1 else "all"
    if cmd in ("slice", "all"):
        scale = BODY / median_size(REFERENCE)
        for sheet in (sys.argv[2:] if cmd == "slice" and len(sys.argv) > 2 else S.SHEETS):
            slice_sheet(sheet, scale)
        logo = os.path.join(KIT, "logo", "logo_marks.png")
        if os.path.exists(logo):
            slice_marks(logo, LOGOS, 1, 4)
    if cmd in ("css", "all"):
        write_css()
    if cmd in ("preview", "all"):
        preview()
    if cmd == "tint":
        tint(*sys.argv[2:6])


if __name__ == "__main__":
    main()
