#!/usr/bin/env python3
"""Everything the game's interface loads at run time, generated from the prototype and the art kit.

    python3 tools/ui/ue_export.py            all steps
    python3 tools/ui/ue_export.py tokens     only game/Content/Ui/tokens.json (no other tool needed)
    python3 tools/ui/ue_export.py --check    exit 1 when tokens.json is older than the prototype's tokens

Writes game/Content/Ui/ (the engine reads these as loose files; nothing here is edited by hand):
    tokens.json   the design tokens of ui/prototype/css/tokens.css (both themes), the icon names, the
                  picture list and the text probe. The one source of the tokens for the game.
    proto.json    the prototype's stand-in game state (js/data.js) and its tool and panel lists (js/hud.js),
                  read by the game as stand-in view-model data and by the comparison harness
    icons.bin     every icon mask of the art kit at 96 px (alpha only, zlib)
    images.bin    the few pictures the interface shows as content (news pictures, the mini-map placeholder,
                  cursors)
    Fonts/*.ttf   Barlow with tabular numerals made the default (Slate cannot switch OpenType features on)

Needs python3, ImageMagick 7 (`magick`) and `chromium`; the font step needs fontTools
(`uv run --with fonttools python3 tools/ui/ue_export.py fonts`). The other steps use no packages.
"""
import base64
import json
import os
import re
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
PROTO = os.path.join(ROOT, "ui", "prototype")
OUT = os.path.join(ROOT, "game", "Content", "Ui")
TMP = os.path.join(ROOT, "art", "out", "ui", "ue")
MASTERS = os.path.join(ROOT, "art", "out", "ui", "icons", "master")
CELL = 96

# Strings measured by both Chromium and the engine, so their text widths can be compared number by number.
PROBE_TEXT = [
    "Express No. 3", "Valley Line", "Running to Millford", "Arrives in 4 days", "Hollowbrook & Western",
    "Overview", "Orders", "Cargo", "History", "Send to depot", "Replace", "Income this year", "Running costs",
    "Wait until full, at most 10 days", "Load what is there and go", "Give this train its own orders",
    "This train follows", "0123456789", "+£1,840", "−£412", "£48,250", "126 / 180", "64 km/h", "2 of 22 years",
    "The quick brown fox jumps over the lazy dog", "EXPERT", "Kestrel 4-4-0", "14 May 1905",
]
PROBE_STYLES = [  # family, weight, size px, letter spacing em
    ["Barlow", 400, 13, 0], ["Barlow", 500, 13, 0], ["Barlow", 600, 13, 0], ["Barlow", 400, 12, 0], ["Barlow", 500, 12, 0],
    ["Barlow", 600, 12, 0], ["Barlow", 500, 11, 0], ["Barlow", 600, 11, 0], ["Barlow", 600, 14, 0.005],
    ["Barlow Semi Condensed", 600, 10, 0.02], ["Barlow Semi Condensed", 600, 10, 0.05], ["Barlow", 600, 20, 0],
]


def run(args, **kw):
    return subprocess.run(args, check=True, capture_output=True, **kw)


# ---------------------------------------------------------------- tokens
def parse_colour(v):
    v = v.strip()
    m = re.fullmatch(r"#([0-9a-fA-F]{6})", v)
    if m:
        h = m.group(1)
        return [int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), 1.0]
    m = re.fullmatch(r"rgba?\(([^)]*)\)", v)
    if m:
        p = [x.strip() for x in m.group(1).split(",")]
        return [int(p[0]), int(p[1]), int(p[2]), float(p[3]) if len(p) > 3 else 1.0]
    return None


def parse_shadow(v):
    """'0 12px 32px rgba(0,0,0,.36), 0 2px 8px rgba(...)' -> [[x, y, blur, [r,g,b,a]], ...]"""
    out = []
    for part in re.findall(r"(-?[\d.]+(?:px)?)\s+(-?[\d.]+(?:px)?)\s+(-?[\d.]+(?:px)?)\s+(rgba?\([^)]*\)|#[0-9a-fA-F]{6})", v):
        out.append([float(part[0].replace("px", "")), float(part[1].replace("px", "")), float(part[2].replace("px", "")), parse_colour(part[3])])
    return out


def css_blocks(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    for m in re.finditer(r"([^{}]+)\{([^{}]*)\}", text):
        yield m.group(1).strip(), dict((k.strip(), v.strip()) for k, v in re.findall(r"(--[\w-]+)\s*:\s*([^;]+);", m.group(2)))


def read_tokens():
    px, ms, ease, fonts, lines = {}, {}, {}, {}, [None] * 14
    themes = {"dark": {"colors": {}, "shadows": {}}, "light": {"colors": {}, "shadows": {}}}
    sources = [os.path.join(PROTO, "css", "tokens.css"), os.path.join(PROTO, "css", "screens.css")]
    for path in sources:
        for sel, props in css_blocks(open(path, encoding="utf-8").read()):
            if not props:
                continue
            sels = [s.strip() for s in sel.split(",")]
            targets = []
            if ":root" in sels:
                targets.append(None)
            if '[data-theme="dark"]' in sels:
                targets.append("dark")
            if '[data-theme="light"]' in sels:
                targets.append("light")
            if not targets:
                continue
            for k, v in props.items():
                name = k[2:]
                m = re.fullmatch(r"ln-(\d+)", name)
                if m:
                    lines[int(m.group(1)) - 1] = parse_colour(v)
                elif name in ("font", "font-tight"):
                    fonts[name] = v.split(",")[0].strip().strip('"')
                elif re.fullmatch(r"-?[\d.]+px", v):
                    px[name] = float(v[:-2])
                elif re.fullmatch(r"[\d.]+ms", v):
                    ms[name] = float(v[:-2])
                elif v.startswith("cubic-bezier"):
                    ease[name] = [float(x) for x in re.findall(r"-?[\d.]+", v)]
                elif name.startswith("shadow"):
                    for t in targets:
                        for theme in ([t] if t else ["dark", "light"]):
                            themes[theme]["shadows"][name] = parse_shadow(v)
                elif parse_colour(v):
                    for t in targets:
                        # ":root, [data-theme=dark]" is the dark theme; a bare ":root" colour holds in both.
                        both = t is None and '[data-theme="dark"]' not in sels
                        for theme in (["dark", "light"] if both else ["dark"] if t in (None, "dark") else ["light"]):
                            themes[theme]["colors"][name] = parse_colour(v)
    assert all(lines), "line colours missing"
    return {"px": px, "ms": ms, "ease": ease, "fonts": fonts, "lines": lines, "themes": themes}


def icon_names():
    js = open(os.path.join(PROTO, "js", "icons.js"), encoding="utf-8").read()
    sheets = json.loads(re.search(r"window\.ICON_SHEETS = (\[.*\]);", js, re.S).group(1))
    names = [n for _, ns in sheets for n in ns]
    # The prototype's CSS calls the chosen company mark "logo".
    css = open(os.path.join(PROTO, "css", "icons.css"), encoding="utf-8").read()
    alias = {}
    for a in ("logo",):
        if re.search(r"\.i-%s\b" % a, css) and a not in names:
            alias[a] = "logo_3"
    return names, alias


def write_tokens(extra=None):
    os.makedirs(OUT, exist_ok=True)
    path = os.path.join(OUT, "tokens.json")
    old = json.load(open(path)) if os.path.exists(path) else {}
    doc = read_tokens()
    names, alias = icon_names()
    doc["source"] = "ui/prototype/css/tokens.css (and the :root block of screens.css). Generated by tools/ui/ue_export.py: do not edit."
    doc["icons"] = {"cell": CELL, "names": names, "alias": alias}
    doc["images"] = (extra or {}).get("images", old.get("images", []))
    doc["probe"] = {"text": PROBE_TEXT, "styles": PROBE_STYLES}
    json.dump(doc, open(path, "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    print("tokens.json: %d sizes, %d colours per theme, %d icons, %d pictures" % (len(doc["px"]), len(doc["themes"]["dark"]["colors"]), len(names), len(doc["images"])))


def check():
    path = os.path.join(OUT, "tokens.json")
    if not os.path.exists(path):
        print("tokens.json is missing: run tools/ui/ue_export.py tokens")
        return 1
    have = json.load(open(path))
    want = read_tokens()
    bad = [k for k in want if have.get(k) != want[k]]
    if bad:
        print("tokens.json is stale (%s): run tools/ui/ue_export.py tokens" % ", ".join(bad))
        return 1
    print("tokens.json matches the prototype")
    return 0


# ---------------------------------------------------------------- fonts
def write_fonts():
    from fontTools.ttLib import TTFont  # noqa: only this step needs the package
    dst = os.path.join(OUT, "Fonts")
    os.makedirs(dst, exist_ok=True)
    for f in sorted(os.listdir(os.path.join(PROTO, "fonts"))):
        src = os.path.join(PROTO, "fonts", f)
        if not f.endswith(".ttf"):
            if f == "OFL.txt":
                open(os.path.join(dst, f), "wb").write(open(src, "rb").read())
            continue
        font = TTFont(src)
        swap = {}
        gsub = font["GSUB"].table
        for rec in gsub.FeatureList.FeatureRecord:
            if rec.FeatureTag == "tnum":
                for li in rec.Feature.LookupListIndex:
                    for sub in gsub.LookupList.Lookup[li].SubTable:
                        sub = getattr(sub, "ExtSubTable", sub)
                        swap.update(getattr(sub, "mapping", {}))
        n = 0
        for table in font["cmap"].tables:
            for code, glyph in list(table.cmap.items()):
                if glyph in swap:
                    table.cmap[code] = swap[glyph]
                    n += 1
        font.save(os.path.join(dst, f))
        print("Fonts/%s: tabular numerals frozen (%d code points)" % (f, n))


# ---------------------------------------------------------------- icons
def write_icons():
    names, _ = icon_names()
    raw = bytearray()
    for n in names:
        p = os.path.join(MASTERS, n + ".png")
        if not os.path.exists(p):
            sys.exit("missing %s: run python3 tools/ui/icons.py slice" % p)
        a = run(["magick", p, "-alpha", "extract", "-depth", "8", "gray:-"]).stdout
        assert len(a) == CELL * CELL, (n, len(a))
        raw += a
    blob = zlib.compress(bytes(raw), 9)
    with open(os.path.join(OUT, "icons.bin"), "wb") as f:
        f.write(b"WBIC" + struct.pack("<III", len(names), CELL, len(raw)) + blob)
    print("icons.bin: %d icons, %d KB" % (len(names), (len(blob) + 16) // 1024))


# ---------------------------------------------------------------- prototype dump (state, mini-map, text widths)
def dump_prototype():
    os.makedirs(TMP, exist_ok=True)
    out = {}
    for era in ("1905", "2040"):
        url = "file://%s/tools/ui/ue_dump.html?capture&era=%s" % (ROOT, era)
        dom = run(["chromium", "--headless", "--hide-scrollbars", "--force-device-scale-factor=1", "--window-size=2560,1440",
                   "--virtual-time-budget=5000", "--allow-file-access-from-files", "--dump-dom", url]).stdout.decode("utf-8")
        m = re.findall(r'<pre id="out">(.*?)</pre>', dom, re.S)
        if not m or not m[-1].strip():
            sys.exit("the prototype dump produced nothing (tools/ui/ue_dump.html)")
        text = m[-1].replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
        out[era] = json.loads(text)
        if "error" in out[era]:
            sys.exit("the prototype dump failed: " + out[era]["error"])
    return out


def write_proto(dump):
    doc = {"source": "ui/prototype/js/data.js and hud.js. Generated by tools/ui/ue_export.py: do not edit.",
           "tools": dump["1905"]["tools"], "panels": dump["1905"]["panels"], "optKeys": dump["1905"]["optKeys"],
           "lineColours": dump["1905"]["lineColours"], "eras": {e: dump[e]["G"] for e in dump}}
    json.dump(doc, open(os.path.join(OUT, "proto.json"), "w", encoding="utf-8"), indent=1, ensure_ascii=False)
    json.dump(dump["1905"]["probe"], open(os.path.join(TMP, "probe_chromium.json"), "w"), indent=1)
    print("proto.json: eras %s, %d tools; text probe -> art/out/ui/ue/probe_chromium.json" % (", ".join(dump), len(doc["tools"])))


# ---------------------------------------------------------------- pictures
def bgra(path_or_args, w, h):
    args = ["magick"] + (path_or_args if isinstance(path_or_args, list) else [path_or_args])
    data = run(args + ["-alpha", "on", "-depth", "8", "bgra:-"]).stdout
    assert len(data) == w * h * 4, (path_or_args, len(data), w, h)
    return data


def write_images(dump):
    images, blobs = [], []

    def add(name, data, w, h, **meta):
        z = zlib.compress(data, 9)
        images.append(dict(name=name, w=w, h=h, **meta))
        blobs.append((w, h, z))

    # News pictures: the toast thumbnail is 72 x 48; stored at four times that for the 200 % scale.
    for era in ("1905", "1960", "2040"):
        src = os.path.join(PROTO, "img", "news_%s.jpg" % era)
        add("news_%s" % era, bgra([src, "-resize", "288x192^", "-gravity", "center", "-extent", "288x192"], 288, 192), 288, 192)
    # The mini-map placeholder: the prototype's code-drawn map, per mode and theme.
    for key, uri in dump["1905"]["minimaps"].items():
        png = os.path.join(TMP, "minimap_%s.png" % key)
        open(png, "wb").write(base64.b64decode(uri.split(",", 1)[1]))
        add("minimap_" + key, bgra(png, 472, 400), 472, 400)
    # Cursors with their hot spots (css/cursors.css), at 1x and 2x.
    css = open(os.path.join(PROTO, "css", "cursors.css"), encoding="utf-8").read()
    for name, hx, hy in re.findall(r"--cur-(\w+): url\([^)]*\) (\d+) (\d+);", css):
        for suffix, mul in (("", 1), ("@2x", 2)):
            p = os.path.join(PROTO, "img", "cursors", name + suffix + ".png")
            w, h = map(int, run(["magick", "identify", "-format", "%w %h", p]).stdout.split())
            add("cursor_%s%s" % (name, "_2x" if mul == 2 else ""), bgra(p, w, h), w, h, hot=[int(hx) * mul, int(hy) * mul])
    with open(os.path.join(OUT, "images.bin"), "wb") as f:
        f.write(b"WBIM" + struct.pack("<I", len(blobs)))
        for w, h, z in blobs:
            f.write(struct.pack("<III", w, h, len(z)) + z)
    print("images.bin: %d pictures, %d KB" % (len(blobs), os.path.getsize(os.path.join(OUT, "images.bin")) // 1024))
    return images


def main():
    args = sys.argv[1:]
    if "--check" in args:
        sys.exit(check())
    steps = args or ["proto", "icons", "fonts", "tokens"]
    extra = {}
    if "proto" in steps or "images" in steps:
        dump = dump_prototype()
        write_proto(dump)
        extra["images"] = write_images(dump)
    if "icons" in steps:
        write_icons()
    if "fonts" in steps:
        try:
            write_fonts()
        except ImportError:
            print("fonts: SKIPPED, fontTools is not installed (uv run --with fonttools python3 tools/ui/ue_export.py fonts)")
    write_tokens(extra)


if __name__ == "__main__":
    main()
