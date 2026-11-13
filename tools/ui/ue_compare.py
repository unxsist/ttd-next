#!/usr/bin/env python3
"""Compares a capture of the game's interface with a capture of the prototype, both over the same flat colour.

    python3 tools/ui/ue_compare.py <game.png> <prototype.png> <out dir> [name=x,y,w,h ...]

For the whole frame and for every named region it writes <name>_side.png (prototype left, game right),
<name>_diff.png (the absolute difference, four times amplified) and prints
    mean      the mean absolute difference per channel, 0..255 (0 = identical)
    >16, >48  the share of pixels whose largest channel difference is above 16 and above 48 levels
    ink       the same mean taken only over pixels that are not flat background in either image (the interface)
Needs ImageMagick 7. No Python packages.
"""
import json
import os
import subprocess
import sys


def run(args):
    return subprocess.run(args, check=True, capture_output=True).stdout


def stats(a, b, crop, bg="#808080"):
    c = ["-crop", "%dx%d+%d+%d" % (crop[2], crop[3], crop[0], crop[1]), "+repage"] if crop else []
    diff = ["magick", "(", a] + c + [")", "(", b] + c + [")", "-compose", "difference", "-composite"]
    mean = float(run(diff + ["-format", "%[fx:mean*255]", "info:"]))
    gray = diff + ["-separate", "-evaluate-sequence", "max"]
    over16 = float(run(gray + ["-threshold", "%.4f%%" % (16 / 255 * 100), "-format", "%[fx:mean*100]", "info:"]))
    over48 = float(run(gray + ["-threshold", "%.4f%%" % (48 / 255 * 100), "-format", "%[fx:mean*100]", "info:"]))
    # Share of the region that is interface in either image: anything more than 2 levels from the flat background.
    def ui(img):
        return ["(", img] + c + ["-fill", bg, "-colorize", "0", "(", "+clone", "-fill", bg, "-colorize", "100", ")", "-compose", "difference", "-composite",
                                 "-separate", "-evaluate-sequence", "max", "-threshold", "%.4f%%" % (2 / 255 * 100), ")"]
    share = float(run(["magick"] + ui(a) + ui(b) + ["-compose", "lighten", "-composite", "-format", "%[fx:mean]", "info:"]))
    return {"mean": round(mean, 3), "over16_pct": round(over16, 3), "over48_pct": round(over48, 3), "ui_share": round(share, 4),
            "ink_mean": round(mean / share, 3) if share > 0 else 0.0}


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    game, proto, out = sys.argv[1:4]
    os.makedirs(out, exist_ok=True)
    regions = [("frame", None)]
    for spec in sys.argv[4:]:
        name, box = spec.split("=")
        regions.append((name, [int(v) for v in box.split(",")]))
    report = {}
    for name, crop in regions:
        c = ["-crop", "%dx%d+%d+%d" % (crop[2], crop[3], crop[0], crop[1]), "+repage"] if crop else []
        run(["magick", "(", proto] + c + [")", "(", game] + c + [")", "+append", os.path.join(out, name + "_side.png")])
        run(["magick", "(", proto] + c + [")", "(", game] + c + [")", "-compose", "difference", "-composite", "-evaluate", "multiply", "4", os.path.join(out, name + "_diff.png")])
        report[name] = stats(game, proto, crop)
        r = report[name]
        print("%-14s mean %6.3f   >16: %6.3f%%   >48: %6.3f%%   interface %5.1f%% of the region, mean over it %6.3f" % (name, r["mean"], r["over16_pct"], r["over48_pct"], r["ui_share"] * 100, r["ink_mean"]))
    json.dump(report, open(os.path.join(out, "report.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
