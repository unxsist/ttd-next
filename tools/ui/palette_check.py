#!/usr/bin/env python3
"""Check the line-colour palette in ui/prototype/css/tokens.css for colour-blind players and against the world.

    python3 tools/ui/palette_check.py            report
    python3 tools/ui/palette_check.py --md       the same as a Markdown table for docs/ui/design-system.md

For normal vision and for simulated protanopia, deuteranopia and tritanopia (Machado, Oliveira and Fernandes 2009,
full severity) it reports the closest pair of colours, measured as distance in OKLab x 100. As a guide: 2 is just
noticeable side by side, 8 is the floor we accept for two thin lines on a map, 12 and more is comfortable.
It also reports the contrast of each colour against typical world colours; where that is low the map still reads,
because a line is always drawn with a dark casing and a light core (see the design system).
"""
import itertools
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NAMES = ["Signal red", "Sky", "Sun", "Jade", "Violet", "Apricot", "Cyan", "Rose", "Navy", "Mint", "Umber", "Slate", "Chalk", "Ink"]
WORLD = {"meadow": "#8FB04A", "wheat": "#E4C15A", "rapeseed": "#F2D52E", "water": "#3E8C8A", "roof": "#B5553A", "forest": "#2F4A2E", "snow": "#EEF2F5"}
SIM = {
    "normal": ((1, 0, 0), (0, 1, 0), (0, 0, 1)),
    "protanopia": ((0.152286, 1.052583, -0.204868), (0.114503, 0.786281, 0.099216), (-0.003882, -0.048116, 1.051998)),
    "deuteranopia": ((0.367322, 0.860646, -0.227968), (0.280085, 0.672501, 0.047413), (-0.011820, 0.042940, 0.968881)),
    "tritanopia": ((1.255528, -0.076749, -0.178779), (-0.078411, 0.930809, 0.147602), (0.004733, 0.691367, 0.303900)),
}
FLOOR = 8.0


def linear(hex_colour):
    v = [int(hex_colour[i:i + 2], 16) / 255.0 for i in (1, 3, 5)]
    return [c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in v]


def oklab(rgb):
    r, g, b = [min(1.0, max(0.0, c)) for c in rgb]
    l = (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b) ** (1 / 3)
    m = (0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b) ** (1 / 3)
    s = (0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b) ** (1 / 3)
    return (0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
            0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s)


def seen(hex_colour, kind):
    rgb = linear(hex_colour)
    return oklab([sum(m * c for m, c in zip(row, rgb)) for row in SIM[kind]])


def dist(a, b):
    return 100 * sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5


def luminance(hex_colour):
    r, g, b = linear(hex_colour)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(a, b):
    la, lb = sorted((luminance(a), luminance(b)), reverse=True)
    return (la + 0.05) / (lb + 0.05)


def main():
    css = open(os.path.join(ROOT, "ui", "prototype", "css", "tokens.css")).read()
    colours = [c.upper() for _, c in sorted(((int(n), c) for n, c in re.findall(r"--ln-(\d+):\s*(#[0-9A-Fa-f]{6})", css)))]
    md = "--md" in sys.argv
    worst_all = 99.0
    if md:
        print("| Vision | Closest pair | Distance | Pairs under %d |" % FLOOR)
        print("|---|---|---|---|")
    for kind in SIM:
        labs = [seen(c, kind) for c in colours]
        pairs = sorted((dist(labs[i], labs[j]), i, j) for i, j in itertools.combinations(range(len(colours)), 2))
        d, i, j = pairs[0]
        worst_all = min(worst_all, d)
        low = ["%s and %s (%.1f)" % (NAMES[a], NAMES[b], x) for x, a, b in pairs if x < FLOOR]
        if md:
            print("| %s | %s and %s | %.1f | %s |" % (kind.capitalize(), NAMES[i], NAMES[j], d, ", ".join(low) or "none"))
        else:
            print("%-13s closest %s and %s: %.1f%s" % (kind, NAMES[i], NAMES[j], d, "   UNDER %d: %s" % (FLOOR, ", ".join(low)) if low else ""))
    if not md:
        print("\ncontrast against the world (WCAG ratio; under 1.5 the casing does the work)")
        print("%-10s %-8s" % ("", "") + " ".join("%-9s" % w for w in WORLD))
        for name, c in zip(NAMES, colours):
            print("%-10s %-8s" % (name, c) + " ".join("%-9.1f" % contrast(c, w) for w in WORLD.values()))
    return 0 if worst_all >= FLOOR else 1


if __name__ == "__main__":
    sys.exit(main())
