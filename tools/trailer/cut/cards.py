#!/usr/bin/env python3
"""The trailer's cards, set with ImageMagick in the interface's ticket-office look (tr-cut, 2026-11-24).

    python3 tools/trailer/cut/cards.py <out dir> [name ...]

Writes full-frame 3440x1440 RGBA PNGs to lay over the picture (ffmpeg overlay):
  card_<name>.png     a title ticket (cards in CARDS)
  age_<n>.png         a later age as a framed print on a cream ticket, its numeral stamped beside it (n = 2..6)
  title.png           FREIGHTBOUND in printed capitals and "In development", for the end shot
  missing_<ID>.png    a plain stand-in for a clip that has not landed yet (opaque)

The ticket is drawn as the game draws it (game/Source/Waybill/Private/Ui/WbUiCore.cpp, EType::Ticket): a cream card
#EEDFBC with four concave corner cuts, a hair-thin dark edge, and a printed double rule inside that follows the cuts;
the type is the game's own Archivo (game/Content/Ui/Fonts, the faces FWbFont::Tight uses for the title), dark ink
#1F2A24 in capitals with 0.05 em tracking as on the title screen (Ui/WbTitle.cpp). Everything painted is the game's own
or GPT image: the paper grain is game/Content/Ui/paper.png (from art/2d/ui3/ticket_paper), the tick stamp
art/2d/ui3/ticket_stamp2/stamp_done.png, the numeral ring art/2d/trailer/stamp_ring/stamp_ring.png, the age paintings
art/2d/trailer/age*/. Only shapes, lines and type are made here (styling, like the interface's panels).
"""
import os
import subprocess
import sys
import tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
FONTS = os.path.join(ROOT, "game", "Content", "Ui", "Fonts")
TIGHT = os.path.join(FONTS, "ArchivoTicket-CondSemiBold.ttf")      # the title's face (FWbFont::Tight, weight 600)
TIGHT_M = os.path.join(FONTS, "ArchivoTicket-CondMedium.ttf")
BODY = os.path.join(FONTS, "ArchivoTicket-Medium.ttf")
PAPER = os.path.join(ROOT, "game", "Content", "Ui", "paper.png")
STAMP_TICK = os.path.join(ROOT, "art", "2d", "ui3", "ticket_stamp2", "stamp_done.png")
STAMP_RING = os.path.join(ROOT, "art", "2d", "trailer", "stamp_ring", "stamp_ring.png")
PAINT = os.path.join(ROOT, "art", "2d", "trailer")

W, H = 3440, 1440
CARD, CARD_SOLID = "#EEDFBC", "#F0E3C5"
INK, INK2, INK3 = "#1F2A24", "#4A5148", "#8C8A7B"
EDGE = ("#3B3828", 0.72)
RULE = ("#34372A", 0.85)                # RuleA
SHADOW = "#30281A"

CARDS = {   # name: (text, stamp)
    "build": ("BUILD A RAILWAY", None),
    "cargo": ("NO MONEY. ONLY CARGO.", None),
    "invent": ("EARN EVERY INVENTION", "tick"),
    "ages": ("SIX AGES", None),
}
DEAL = {2: (-60, 14, -1.6), 3: (48, -18, 1.1), 4: (-28, 22, -0.7), 5: (56, 6, 1.4), 6: (0, -6, 0.0)}
AGES = {2: ("age2_steel", "II"), 3: ("age3_diesel", "III"), 4: ("age4_electric_b", "IV"), 5: ("age5_modern", "V"),
        6: ("age6_launch", "VI")}


def magick(*a):
    subprocess.run(["magick", *[str(x) for x in a]], check=True)


def shape_mask(path, w, h, inset, notch):
    """White where the card is (inset from the outer edge, its corner cuts grown by the same inset), black elsewhere."""
    r = notch + inset
    magick("-size", f"{w}x{h}", "xc:black", "-fill", "white",
           "-draw", f"rectangle {inset},{inset} {w - 1 - inset},{h - 1 - inset}", "-fill", "black",
           "-draw", f"circle 0,0 {r},0", "-draw", f"circle {w - 1},0 {w - 1 - r},0",
           "-draw", f"circle 0,{h - 1} {r},{h - 1}", "-draw", f"circle {w - 1},{h - 1} {w - 1 - r},{h - 1}",
           "-alpha", "off", path)


def ticket(out, w, h, k=3.0, fill=CARD, notch=None, tmp=None):
    """A ticket card of w x h with its edge, double rule and paper grain, as an RGBA PNG (no shadow)."""
    n = notch if notch is not None else round(9 * k)
    t = tmp or tempfile.mkdtemp()
    m = lambda name: os.path.join(t, name)
    # the game: RuleInset 3.5 and RuleGap 2.6 at scale 1 (the outer rule a little heavier, as in the painting)
    d0, e = 0, max(1, round(0.75 * k))
    r1, t1 = round(3.5 * k), max(2, round(1.0 * k))
    r2, t2 = r1 + t1 + round(2.6 * k), max(1, round(0.6 * k))
    for name, ins in (("m0", d0), ("me", e), ("r1a", r1), ("r1b", r1 + t1), ("r2a", r2), ("r2b", r2 + t2)):
        shape_mask(m(name + ".png"), w, h, ins, n)
    magick("-size", f"{w}x{h}", f"xc:{fill}", "(", "-size", f"{w}x{h}", f"tile:{PAPER}", ")",
           "-compose", "over", "-composite", m("fill.png"))
    # edge and rules as masks: a band between two insets
    magick(m("m0.png"), m("me.png"), "-compose", "minus_src", "-composite", m("edge.png"))
    magick(m("r1a.png"), m("r1b.png"), "-compose", "minus_src", "-composite", m("rule1.png"))
    magick(m("r2a.png"), m("r2b.png"), "-compose", "minus_src", "-composite", m("rule2.png"))
    def layer(colour, alpha, mask):   # a flat colour whose opacity is the mask times alpha
        return ["(", "-size", f"{w}x{h}", f"xc:{colour}", "(", mask, "-evaluate", "multiply", str(alpha), ")",
                "-alpha", "off", "-compose", "copy_opacity", "-composite", ")", "-compose", "over", "-composite"]
    magick(m("fill.png"), "-alpha", "off", m("m0.png"), "-alpha", "off", "-compose", "copy_opacity", "-composite",
           *layer(EDGE[0], EDGE[1], m("edge.png")), *layer(RULE[0], RULE[1], m("rule1.png")),
           *layer(RULE[0], RULE[1], m("rule2.png")), out)


def with_shadow(src, out, k=3.0):
    """The card's soft warm shadow (the look's Shadow: 0,2,6 at 0.26 and 0,0.5,1.5 at 0.16, at scale k)."""
    magick(src, "(", "+clone", "-background", SHADOW, "-shadow", f"30x{6 * k / 2:.1f}+0+{round(3 * k)}", ")",
           "(", "-clone", "0", "-background", SHADOW, "-shadow", f"18x{1.5 * k / 2:.1f}+0+{round(0.7 * k)}", ")",
           "-delete", "0", "-background", "none", "-layers", "merge", "+repage",
           src, "-gravity", "northwest", "-geometry", f"+{round(6 * k)}+{round(6 * k) - round(3 * k)}",
           "-compose", "over", "-composite", out)


def lifted_stamp(src, out, size, ink=INK, tmp=None):
    """A GPT-image stamp lifted off its white ground (as tools/ui/ticket_stamp.py does: the alpha is how far a pixel
    is from white, so the print's mottling and ragged edges stay its own), inked in `ink`."""
    magick(src, "-alpha", "off", "(", "+clone", "-fill", ink, "-colorize", "100", ")",
           "(", "-clone", "0", "-colorspace", "gray", "-negate", "-level", "4%,75%", ")",
           "-delete", "0", "-alpha", "off", "-compose", "copy_opacity", "-composite", "-resize", f"{size}x{size}", out)


def text_size(text, font, pt, kern):
    r = subprocess.run(["magick", "-font", font, "-pointsize", str(pt), "-kerning", str(kern), "label:" + text,
                        "-format", "%w %h", "info:"], capture_output=True, text=True, check=True)
    return [int(v) for v in r.stdout.split()]


def title_card(name, text, stamp, outdir, tmp):
    pt = 150                                   # cap height about 105 px at 3440
    kern = round(pt * 0.05)
    tw, th = text_size(text, TIGHT, pt, kern)
    w, h = tw + 2 * 150, 300
    ticket(os.path.join(tmp, "t.png"), w, h, tmp=tmp)
    # type: optically centred on the cap height (Archivo's caps sit a little high in the label box)
    magick(os.path.join(tmp, "t.png"), "-font", TIGHT, "-pointsize", pt, "-kerning", kern, "-fill", INK,
           "-gravity", "center", "-annotate", "+0+6", text, os.path.join(tmp, "tt.png"))
    with_shadow(os.path.join(tmp, "tt.png"), os.path.join(tmp, "ts.png"))
    out = os.path.join(outdir, f"card_{name}.png")
    magick("-size", f"{W}x{H}", "xc:none", os.path.join(tmp, "ts.png"), "-gravity", "center", "-compose", "over",
           "-composite", out)
    if stamp == "tick":
        s = 250
        lifted_stamp(STAMP_TICK, os.path.join(tmp, "st.png"), s, tmp=tmp)
        magick(out, "(", os.path.join(tmp, "st.png"), "-background", "none", "-rotate", "-9", ")",
               "-gravity", "center", "-geometry", f"+{w // 2 - 20}+{-h // 2 + 40}", "-compose", "over",
               "-composite", out)
    print(out)


def age_card(n, outdir, tmp):
    job, numeral = AGES[n]
    src = os.path.join(PAINT, job, job + ".png")
    out = os.path.join(outdir, f"age_{n}.png")
    pw, ph = 1650, 1100                       # the print (the paintings are 1536 x 1024: a 7 % enlargement)
    side = 760 if n == 6 else 470             # the column beside the print: the numeral stamp (and the launch's line)
    pad = 70
    w, h = pad + pw + side, ph + 2 * pad + 40
    ticket(os.path.join(tmp, "a.png"), w, h, fill=CARD_SOLID, tmp=tmp)
    if os.path.exists(src):
        # the print: the painting with a thin cream margin and a dark printed frame line, like a plate in a book
        magick(src, "-resize", f"{pw}x{ph}^", "-gravity", "center", "-extent", f"{pw}x{ph}",
               "-bordercolor", INK, "-border", "3", "-bordercolor", CARD_SOLID, "-border", "14",
               "-bordercolor", "rgba(31,42,36,0.55)", "-border", "2", os.path.join(tmp, "p.png"))
    else:
        magick("-size", f"{pw + 34}x{ph + 34}", f"xc:{INK3}", "-font", BODY, "-pointsize", 60, "-fill", CARD,
               "-gravity", "center", "-annotate", "+0+0", f"painting {job} not made yet", os.path.join(tmp, "p.png"))
    px, py = pad - 17, pad + 20 - 17
    magick(os.path.join(tmp, "a.png"), os.path.join(tmp, "p.png"), "-gravity", "northwest", "-geometry",
           f"+{px}+{py}", "-compose", "over", "-composite", os.path.join(tmp, "a2.png"))
    cx = pad + pw + side // 2
    # the numeral stamp: the GPT-image ring, the numeral set in the same ink inside it, the whole a little askew
    ring = 330
    if os.path.exists(STAMP_RING):
        lifted_stamp(STAMP_RING, os.path.join(tmp, "ring.png"), ring, tmp=tmp)
    else:
        magick("-size", f"{ring}x{ring}", "xc:none", "-fill", "none", "-stroke", INK, "-strokewidth", 12,
               "-draw", f"circle {ring // 2},{ring // 2} {ring // 2},{18}", os.path.join(tmp, "ring.png"))
    npt = {1: 190, 2: 190, 3: 170}[len(numeral)]
    magick(os.path.join(tmp, "ring.png"), "-font", TIGHT, "-pointsize", npt, "-kerning", round(npt * 0.04),
           "-fill", "rgba(31,42,36,0.9)", "-gravity", "center", "-annotate", "+0+8", numeral,
           "-background", "none", "-rotate", str({2: -7, 3: 5, 4: -4, 5: 8, 6: -6}[n]), os.path.join(tmp, "num.png"))
    ny = 300 if n == 6 else h // 2 - 40
    cmd = [os.path.join(tmp, "a2.png"), os.path.join(tmp, "num.png"), "-gravity", "northwest", "-geometry",
           f"+{cx - ring // 2 - 10}+{ny - ring // 2}", "-compose", "over", "-composite",
           "-font", TIGHT_M, "-pointsize", 44, "-kerning", 5, "-fill", INK3, "-gravity", "southeast",
           "-annotate", f"+{side // 2 - 120}+{pad + 10}", "CONCEPT"]
    if n == 6:
        lines = ["FROM STEAM", "TO THE STARS"]
        pt = 120
        while max(text_size(t, TIGHT, pt, round(pt * 0.05))[0] for t in lines) > side - 110:
            pt -= 4
        cmd += ["-font", TIGHT, "-pointsize", pt, "-kerning", round(pt * 0.05), "-fill", INK, "-gravity", "north",
                "-interline-spacing", -4, "-annotate", f"+{cx - w // 2}+{ny + ring // 2 + 90}", "\n".join(lines)]
    magick(*cmd, os.path.join(tmp, "a3.png"))
    with_shadow(os.path.join(tmp, "a3.png"), os.path.join(tmp, "as.png"))
    # dealt like a deck: each print lies a little askew on the one before, so their edges peek out
    dx, dy, rot = DEAL[n]
    magick(os.path.join(tmp, "as.png"), "-background", "none", "-rotate", rot, os.path.join(tmp, "ar.png"))
    magick("-size", f"{W}x{H}", "xc:none", os.path.join(tmp, "ar.png"), "-gravity", "center", "-geometry",
           f"{dx:+d}{dy:+d}", "-compose", "over", "-composite", out)
    print(out)


def end_title(outdir, tmp):
    """FREIGHTBOUND as on the title screen (Tight 600, capitals, 0.05 em) on a ticket, "In development" below."""
    pt = 200
    kern = round(pt * 0.05)
    tw, th = text_size("FREIGHTBOUND", TIGHT, pt, kern)
    sw, sh = text_size("IN DEVELOPMENT", TIGHT_M, 52, 7)
    w, h = tw + 2 * 160, 420
    ly, lx0, lx1 = h - 112, sw // 2 + 40, sw // 2 + 150     # the leaders beside the small line, at its middle
    ticket(os.path.join(tmp, "e.png"), w, h, k=3.6, tmp=tmp)
    magick(os.path.join(tmp, "e.png"), "-font", TIGHT, "-pointsize", pt, "-kerning", kern, "-fill", INK,
           "-gravity", "north", "-annotate", "+0+70", "FREIGHTBOUND",
           "-stroke", "rgba(52,55,42,0.6)", "-strokewidth", 2,
           "-draw", f"line {w // 2 - lx1},{ly} {w // 2 - lx0},{ly}",
           "-draw", f"line {w // 2 + lx0},{ly} {w // 2 + lx1},{ly}", "-stroke", "none",
           "-font", TIGHT_M, "-pointsize", 52, "-kerning", 7, "-fill", INK2, "-gravity", "south",
           "-annotate", "+0+92", "IN DEVELOPMENT", os.path.join(tmp, "et.png"))
    with_shadow(os.path.join(tmp, "et.png"), os.path.join(tmp, "es.png"), k=3.6)
    out = os.path.join(outdir, "title.png")
    magick("-size", f"{W}x{H}", "xc:none", os.path.join(tmp, "es.png"), "-gravity", "center", "-geometry", "+0-60",
           "-compose", "over", "-composite", out)
    print(out)


def missing(clip, what, outdir):
    out = os.path.join(outdir, f"missing_{clip}.png")
    magick("-size", f"{W}x{H}", "xc:#26302A", "-font", TIGHT, "-pointsize", 150, "-kerning", 8, "-fill", "#C9BC9C",
           "-gravity", "center", "-annotate", "+0-60", f"CLIP {clip}", "-font", BODY, "-pointsize", 56, "-kerning",
           2, "-fill", "#8C8A7B", "-annotate", "+0+90", f"not landed yet: {what}", out)
    print(out)


if __name__ == "__main__":
    outdir = sys.argv[1]
    names = sys.argv[2:]
    os.makedirs(outdir, exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="cards_")
    for name, (text, stamp) in CARDS.items():
        if not names or name in names:
            title_card(name, text, stamp, outdir, tmp)
    for n in AGES:
        if not names or f"age{n}" in names:
            age_card(n, outdir, tmp)
    if not names or "title" in names:
        end_title(outdir, tmp)
