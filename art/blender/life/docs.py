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

from verdicts import CONVENTIONS, VERDICTS, FAMILY, INTRO, WEAKEST  # noqa: E402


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


def tile(sheets, aid, kind, dst):
    """Cuts one asset out of its contact frame (sheets.py). near = 700 x 620 px of the 3840 frame (148 px per metre). far = the same cut reduced to a
    third (48 px per metre, the far camera's density) and shown at 3x with hard pixels, so what survives at gameplay zoom can be judged."""
    b = sheets.get(aid)
    if not b:
        return False
    src = os.path.join(REV, f"sheet_{b['group']}_near.jpg")
    if not os.path.exists(src):
        return False
    W, H, w, h = 3840, 2160, 700, 620
    x = int(min(max(b["u"] * W - w / 2, 0), W - w))
    y = int(min(max(b["v"] * H - h * 0.58, 0), H - h))
    cmd = ["magick", src, "-crop", f"{w}x{h}+{x}+{y}", "+repage"]
    if kind == "far":
        cmd += ["-filter", "box", "-resize", "33.333%", "-filter", "point", "-resize", "300%"]
    cmd += ["-quality", "84", "-strip", dst]
    subprocess.run(cmd, check=True)
    return True


RETIRED = {"person_walk_man_a": "person_traveller_a (walk)", "person_walk_woman_a": "person_traveller_b (walk)", "animal_horse_b": "animal_horse_a (walk)",
           "animal_bird_a": "animal_rook_a and animal_starling_a (fly, glide, perch)"}
ANIMATED = ("; **animated** (2026-11-13): a numpy skeleton, skin weights from the sculpt's bone-tagged parts, every clip written as poses in code, hair and cloth "
            "following through a damped spring and skirts hung from the waist and pushed by the legs (`cloth.py`), each frame's vertex positions and normals baked to "
            "`<id>_vat_pos.exr` / `<id>_vat_nrm.png` (`rig.py`)")


def write_log(sc):
    """the working notes from the sidecars."""
    os.makedirs(os.path.join(ROOT, "docs", "assets-log"), exist_ok=True)
    with open(os.path.join(ROOT, "docs", "assets-log", "life.md"), "w") as f:
        f.write("# Asset log: life (figures, animals, props of daily life)\n\n"
                "Every 3D asset below is scripted Blender 5.2 (headless on the build PC), built by `art/blender/life/build_all.py` (the static props and the first-pass figures) and, for "
                "everything that moves, by `actors.py`, `herd.py` and `washing.py`. No asset packs, no image-to-3D, no scans, no motion capture: every movement is written in code. "
                "Their textures are painted in numpy from Cycles bakes of that geometry: flat paints chosen in `common.py`, ambient occlusion, curvature, edges, "
                "world position and normal, tangent normals. Two things in the albedo are not pure geometry and are disclosed here: the grain on bare and painted timber is sampled "
                "from the shared world texture `art/2d/world/timber_dark/albedo.png` (an AI-generated GPT image swatch made by the texture work), and the weathering "
                "(dirt, streaks, chipped paint, rust, moss) is flat colours laid through masks computed from the bakes and 3D noise. The GPT image outputs listed first are "
                "concept art only and are not in the game.\n\n"
                "## Generated images (AI: GPT image )\n\n| File | What | Tool | Date |\n|---|---|---|---|\n")
        for job, what in (("figures_concept", "concept sheet: a row of twelve painted model-railway figures of 1905, the target for the figure generator"),
                          ("platform_gamecam", "game-camera concept of the platform scene with furniture, luggage and the waiting crowd"),
                          ("meadow_gamecam", "game-camera concept of the meadow: cows, sheep, hay cart, pony trap, farm dressing")):
            p = os.path.join(ROOT, "art", "2d", "life", job, job + ".png")
            if os.path.exists(p):
                f.write(f"| `art/2d/life/{job}/{job}.png` | {what} | GPT image  | {DATE} |\n")
        f.write("\n## 3D assets (scripted Blender, no AI-generated content in the shipped files)\n\n| Asset | Category | What | Made how | Date |\n|---|---|---|---|---|\n")
        for aid, d in sc.items():
            how = "SDF sculpt in numpy, meshed with OpenVDB, decimated; paint, wash, dry-brush, weathering and normal map from Cycles bakes" if d.get("textures", 0) >= 3 else \
                  ("hand-written 16-triangle mesh, one flat material" if "bird" in aid else "chamfered boards, lathed and swept parts (some with an SDF-sculpted load or hull); paint, wash, edge wear and weathering from Cycles bakes; timber grain from the shared world texture timber_dark (GPT image)")
            gen = "people.py + figure.py" if aid.startswith("person_") else "animals.py" if aid.startswith("animal_") else "props.py"
            date = DATE
            if d.get("vat"):
                clips = ", ".join(c["name"] for c in d["vat"]["clips"])
                gen = ("actors.py + figure.py + motion.py" if aid.startswith("person_") else "washing.py + props.py" if aid.startswith("prop_") else
                       "herd.py + birds.py" if aid.split("_")[1] in ("duck", "hen", "rook", "starling") else
                       "herd.py + horse.py + quad.py" if aid.split("_")[1] == "horse" else "herd.py + quad.py")
                if aid.startswith("prop_"):
                    how = ("thin sheets on a grid with pegs, paint and weathering from Cycles bakes; **animated** (2026-11-13): the wind written straight into every frame's vertex "
                           "positions in numpy, baked to `<id>_vat_pos.exr` / `<id>_vat_nrm.png` (`rig.py`)")
                else:
                    how = how.replace("paint, wash, dry-brush, weathering", "paint, a trace of shade in the creases, weathering") + ANIMATED
                how += f". Clips: {clips}"
                date = "2026-11-13"
            old = [v for k, v in RETIRED.items() if aid.startswith(k + "_")]
            if old:
                how += f". **Retired** 2026-11-13: replaced by {old[0]}; the file stays until the map's registry no longer names it"
            f.write(f"| `{aid}` | {d['category']} | {d.get('about', '')} | {how} (`art/blender/life/{gen}`) | {date} |\n")



def main():
    os.makedirs(DST, exist_ok=True)
    sp = os.path.join(REV, "sheets.json")
    sheets = json.load(open(sp)) if os.path.exists(sp) else {}
    for f in glob.glob(os.path.join(DST, "*.jpg")):
        os.remove(f)
    sc = sidecars()
    rows = []
    for aid, d in sc.items():
        if aid.endswith(("_wheels", "_wheels_front", "_wheels_rear")):
            continue
        far = tile(sheets, aid, "far", os.path.join(DST, aid + "_01_far.jpg"))
        near = tile(sheets, aid, "near", os.path.join(DST, aid + "_02_near.jpg"))
        macro = img(os.path.join(REV, aid + "_macro.jpg"), os.path.join(DST, aid + "_03_macro.jpg"), None, 1200, 82)
        sheet = img(os.path.join(REV, "..", "sheet", aid + "_sheet.jpg"), os.path.join(DST, aid + "_04_sheet.jpg"), None, 1600, 72)
        v, why = VERDICTS.get(aid, ("not yet", "no verdict written"))
        pics = " ".join(f"[{n}]({aid}_{k}.jpg)" for n, k, ok in (("far", "01_far", far), ("near", "02_near", near), ("macro", "03_macro", macro), ("sheet", "04_sheet", sheet)) if ok)
        rows.append(f"| `{aid}` | {d.get('about', '')} | {d['tris']} | **{v}** | {why} | {pics} |")
    fam = []
    for name, text in FAMILY:
        src = os.path.join(REV, name + ".jpg")
        if img(src, os.path.join(DST, name + ".jpg"), None, 1600, 84):
            fam.append(f"### {text}\n\n![{name}]({name}.jpg)\n")
    with open(os.path.join(DST, "README.md"), "w") as f:
        f.write(INTRO.strip() + "\n\n## Family shots\n\n" + "\n".join(fam) + "\n## Every asset\n\n"
                "Near and far are tiles cut from the contact frames above, rendered through `wb.gamecam` (`sheets.py`) with the near camera's lens, elevation, sun and grass at the "
                "near camera's pixel density (148 px per metre). **The far tile is that same cut reduced to the far camera's 48 px per metre and shown at 3x with hard pixels; it is not a "
                "separate render from 150 m.** They are not 160 separate renders because the build PC's GPU was shared and queued; the family shots are real far, mid and near renders. "
                "The red figure beside props and animals is the 1.7 m scale proxy of the review rig.\n\n"
                "| Asset | What | Tris | Verdict | Why | Renders |\n|---|---|---|---|---|---|\n" + "\n".join(rows) + "\n\n" + WEAKEST.strip() + "\n\n" + CONVENTIONS.strip() + "\n")
    write_log(sc)
    print(len(rows), "assets,", len(fam), "family shots ->", DST)


if __name__ == "__main__":
    import sys
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()
