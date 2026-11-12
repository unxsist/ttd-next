#!/usr/bin/env python3
"""Tune the line-colour palette so every pair stays apart for colour-blind players.

    python3 tools/ui/palette_tune.py [iterations]     prints the tuned --ln-* colours; paste them into tokens.css

Each colour may move a little around its starting point (hue within 16 degrees, lightness within 0.16, chroma between
55 % and 115 % of the start, all in OKLCH). A seeded random hill climb raises the smallest distance between any two
colours as seen with normal vision, protanopia, deuteranopia and tritanopia (see palette_check.py). The result is
deterministic for a given start and iteration count.
"""
import itertools
import math
import random
import sys

import palette_check as P

START = ["#D6374F", "#2F8FE8", "#F2C230", "#25A565", "#9166E0", "#F47B20", "#19BFD3", "#E660A8", "#2D4C9E", "#A5CF3F", "#8A5A3B", "#66727F", "#F4F1EA", "#1E232B"]


def to_lch(hex_colour):
    L, a, b = P.oklab(P.linear(hex_colour))
    return [L, math.hypot(a, b), math.atan2(b, a)]


def to_hex(lch):
    L, C, h = lch
    for _ in range(40):                         # pull the chroma in until the colour fits sRGB
        a, b = C * math.cos(h), C * math.sin(h)
        l = (L + 0.3963377774 * a + 0.2158037573 * b) ** 3
        m = (L - 0.1055613458 * a - 0.0638541728 * b) ** 3
        s = (L - 0.0894841775 * a - 1.2914855480 * b) ** 3
        rgb = (4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s, -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
               -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)
        if all(-0.0005 <= c <= 1.0005 for c in rgb):
            break
        C *= 0.96
    out = [min(1.0, max(0.0, c)) for c in rgb]
    out = [12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055 for c in out]
    return "#" + "".join("%02X" % int(round(c * 255)) for c in out)


def score(colours):
    worst, total = 99.0, 0.0
    for kind in P.SIM:
        labs = [P.seen(c, kind) for c in colours]
        d = min(P.dist(labs[i], labs[j]) for i, j in itertools.combinations(range(len(colours)), 2))
        worst = min(worst, d)
        total += d
    return worst + total * 0.02


def main():
    n = int(sys.argv[1]) if len(sys.argv) > 1 else 6000
    rnd = random.Random(1905)
    start = [to_lch(c) for c in START]
    cur = [s[:] for s in start]
    best = score([to_hex(c) for c in cur])
    for it in range(n):
        i = rnd.randrange(len(cur))
        trial = [c[:] for c in cur]
        step = 1.0 - 0.7 * it / n
        t, s = trial[i], start[i]
        t[0] = min(s[0] + 0.16, max(s[0] - 0.16, min(0.97, max(0.2, t[0] + rnd.gauss(0, 0.035 * step)))))
        t[1] = min(s[1] * 1.15, max(s[1] * 0.55, t[1] + rnd.gauss(0, 0.012 * step)))
        t[2] = min(s[2] + math.radians(16), max(s[2] - math.radians(16), t[2] + rnd.gauss(0, math.radians(5) * step)))
        sc = score([to_hex(c) for c in trial])
        if sc > best:
            best, cur = sc, trial
    out = [to_hex(c) for c in cur]
    print("score %.2f" % best)
    print("  " + " ".join("--ln-%d: %s;" % (i + 1, c) for i, c in enumerate(out)))


if __name__ == "__main__":
    main()
