#!/usr/bin/env python3
"""Runs on the small machine (plain Python + ImageMagick): turns the pulled review renders and sidecars into the hand-over docs.

    python3 art/blender/life/docs.py

Writes docs/art/review/life/*.jpg (small JPGs: far is the middle of the frame, near is the whole frame), README.md there
from VERDICTS below, and the working notes
"""
import glob
import json
import os
import subprocess

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
REV = os.path.join(ROOT, "art", "out", "life", "review")
DST = os.path.join(ROOT, "docs", "art", "review", "life")
DATE = "2026-11-12"

from verdicts import VERDICTS, FAMILY, INTRO, WEAKEST  # noqa: E402


def sidecars():
    out = {}
    for cat in ("life", "prop"):
        for p in sorted(glob.glob(os.path.join(ROOT, "art", "export", cat, "*.json"))):
            d = json.load(open(p))
            if cat == "prop" and not d["id"].startswith("prop_life_"):
                continue
            out[d["id"]] = d
    return out


def img(src, dst, crop=None, width=960, q=80):
    if not os.path.exists(src):
        return False
    cmd = ["magick", src]
    if crop:
        cmd += ["-gravity", "center", "-crop", crop, "+repage"]
    cmd += ["-resize", f"{width}x", "-quality", str(q), "-strip", dst]
    subprocess.run(cmd, check=True)
    while os.path.getsize(dst) > 390_000 and q > 40:
        q -= 8
        cmd[-3] = str(q)
        subprocess.run(cmd, check=True)
    return True


def main():
    os.makedirs(DST, exist_ok=True)
    for f in glob.glob(os.path.join(DST, "*.jpg")):
        os.remove(f)
    sc = sidecars()
    rows = []
    for aid, d in sc.items():
        if aid.endswith(("_wheels", "_wheels_front", "_wheels_rear")):
            continue
        far = img(os.path.join(REV, aid + "_far.jpg"), os.path.join(DST, aid + "_01_far.jpg"), "50%x50%+0+0", 640, 82)
        near = img(os.path.join(REV, aid + "_near.jpg"), os.path.join(DST, aid + "_02_near.jpg"), None, 800, 80)
        v, why = VERDICTS.get(aid, ("not yet", "no verdict written"))
        pics = " ".join(f"[{n}]({aid}_{k}.jpg)" for n, k, ok in (("far", "01_far", far), ("near", "02_near", near)) if ok)
        rows.append(f"| `{aid}` | {d.get('about', '')} | {d['tris']} | **{v}** | {why} | {pics} |")
    fam = []
    for name, text in FAMILY:
        src = os.path.join(REV, name + ".jpg")
        if img(src, os.path.join(DST, name + ".jpg"), None, 1600, 84):
            fam.append(f"### {text}\n\n![{name}]({name}.jpg)\n")
    with open(os.path.join(DST, "README.md"), "w") as f:
        f.write(INTRO.strip() + "\n\n## Family shots\n\n" + "\n".join(fam) + "\n## Every asset\n\n"
                "Far = the game camera at 150 m (the middle of the frame), near = at 30 m. The red figure in prop and animal renders is the 1.7 m scale proxy of the review rig.\n\n"
                "| Asset | What | Tris | Verdict | Why | Renders |\n|---|---|---|---|---|---|\n" + "\n".join(rows) + "\n\n" + WEAKEST.strip() + "\n")
    os.makedirs(os.path.join(ROOT, "docs", "assets-log"), exist_ok=True)
    with open(os.path.join(ROOT, "docs", "assets-log", "life.md"), "w") as f:
        f.write("# Asset log: life (figures, animals, props of daily life)\n\n"
                "Every 3D asset below is scripted Blender 5.2 (headless on the build PC), built by `art/blender/life/build_all.py`. No asset packs, no image-to-3D, no scans. "
                "Their textures are bakes from that geometry (flat paints chosen in `common.py`, ambient occlusion, curvature, edges, tangent normals); no texture was drawn in code and "
                "none came from an image model. The GPT image outputs are concept art only and are not in the game.\n\n"
                "## Generated images (AI: GPT image )\n\n| File | What | Tool | Date |\n|---|---|---|---|\n")
        for job, what in (("figures_concept", "concept sheet: a row of twelve painted model-railway figures of 1905, the target for the figure generator"),
                          ("platform_gamecam", "game-camera concept of the platform scene with furniture, luggage and the waiting crowd"),
                          ("meadow_gamecam", "game-camera concept of the meadow: cows, sheep, hay cart, pony trap, farm dressing")):
            p = os.path.join(ROOT, "art", "2d", "life", job, job + ".png")
            if os.path.exists(p):
                f.write(f"| `art/2d/life/{job}/{job}.png` | {what} | GPT image  | {DATE} |\n")
        f.write("\n## 3D assets (scripted Blender, no AI-generated content in the shipped files)\n\n| Asset | Category | What | Made how | Date |\n|---|---|---|---|---|\n")
        for aid, d in sc.items():
            how = "SDF sculpt in numpy, meshed with OpenVDB, decimated; paint, wash, dry-brush and normal map baked in Cycles" if d.get("textures", 0) >= 3 else \
                  ("hand-written 16-triangle mesh, one flat material" if "bird" in aid else "chamfered boards, lathed and swept parts (some with an SDF-sculpted load or hull); paint, wash and edge highlights baked in Cycles")
            gen = "people.py + figure.py" if aid.startswith("person_") else "animals.py" if aid.startswith("animal_") else "props.py"
            f.write(f"| `{aid}` | {d['category']} | {d.get('about', '')} | {how} (`art/blender/life/{gen}`) | {DATE} |\n")
    print(len(rows), "assets,", len(fam), "family shots ->", DST)


if __name__ == "__main__":
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()
