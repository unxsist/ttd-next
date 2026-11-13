#!/usr/bin/env python3
"""Runs on the small machine (plain Python + ImageMagick): the review page of everything that moves, and the asset log.

    python3 art/blender/life/docs_motion.py

Reads the sidecars in art/export/life (those with a "vat" block), the strips in art/out/life/strips/ and the playback
frames and report in art/out/life/play/. Writes docs/art/review/life/MOTION.md with small JPGs under
docs/art/review/life/motion/, and the working notes (docs.write_log).
"""
import glob
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import docs  # noqa: E402
from verdicts_motion import INTRO, NOT_GOOD_ENOUGH, VERDICTS  # noqa: E402

ROOT = docs.ROOT
OUT = os.path.join(ROOT, "art", "out", "life")
DST = os.path.join(ROOT, "docs", "art", "review", "life")


def small(src, dst, width, q=74, crop=None):
    if not os.path.exists(src):
        return False
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    cmd = ["magick", src]
    if crop:
        cmd += ["-gravity", "center", "-crop", crop, "+repage"]
    subprocess.run(cmd + ["-resize", f"{width}x>", "-quality", str(q), "-strip", dst], check=True)
    return True


def clip_text(c, fps):
    t = f"`{c['name']}` {c['frames']} f ({c['frames'] / fps:.1f} s)"
    if not c.get("loop", True):
        t += f", plays once, ends {c.get('advance_m', 0):.2f} m on and {c.get('rise_m', 0):.2f} m up"
    if c.get("stride_m"):
        t += f", {c['stride_m']:.2f} m a loop = {c['speed_mps']:.2f} m/s"
    s = c.get("foot_slide_cm_per_frame")
    if s:
        t += f", slide {s['max']:.2f}"
    if c.get("leg_overreach_m"):
        t += f", **leg overreach {c['leg_overreach_m']} m**"
    return t


def main():
    sc = {k: v for k, v in docs.sidecars().items() if v.get("vat")}
    for f in glob.glob(os.path.join(DST, "motion", "*.jpg")):
        os.remove(f)
    rows, worst = [], 0.0
    order = sorted(sc, key=lambda a: (0 if a.startswith("person_") else 1 if a.startswith("animal_") else 2, a))
    for aid in order:
        d = sc[aid]
        v = d["vat"]
        pic = small(os.path.join(OUT, "strips", aid + ".jpg"), os.path.join(DST, "motion", aid + ".jpg"), 1100, 64)
        far = small(os.path.join(OUT, "strips", aid + "_far.jpg"), os.path.join(DST, "motion", aid + "_far.jpg"), 760, 60, crop="1240x700+0+0")
        face = small(os.path.join(OUT, "strips", aid + "_face.jpg"), os.path.join(DST, "motion", aid + "_face.jpg"), 520, 66)
        for c in v["clips"]:
            worst = max(worst, (c.get("foot_slide_cm_per_frame") or {}).get("max", 0.0) if c["name"] != "peck" else 0.0)
        verdict, why = VERDICTS.get(aid, ("not yet", "no verdict written"))
        rows.append(f"| `{aid}` | {d.get('about', '')} | {d['tris']} / {v['verts']} | {'<br>'.join(clip_text(c, v['fps']) for c in v['clips'])} | **{verdict}** | {why} | "
                    + (f"[close](motion/{aid}.jpg)" if pic else "") + (f" [game&nbsp;camera](motion/{aid}_far.jpg)" if far else "") + (f" [portrait](motion/{aid}_face.jpg)" if face else "") + " |")
    play = []
    for name, text in (("far_000", "The meadow from the game camera (far, 150 m), every asset read back from its exported files"),
                       ("far_024", "The same, 24 frames (0.8 s) later"),
                       ("walk_000", "The path, close (34 m)"), ("walk_012", "The path, 12 frames (0.4 s) later"),
                       ("herd_000", "The herd, close (46 m)"), ("herd_024", "The herd, 24 frames later")):
        if small(os.path.join(OUT, "play", name + ".jpg"), os.path.join(DST, "motion", "play_" + name + ".jpg"), 1400, 72):
            play.append(f"### {text}\n\n![{name}](motion/play_{name}.jpg)\n")
    rep_path = os.path.join(OUT, "play", "report.json")
    check = ""
    if os.path.exists(rep_path):
        rep = json.load(open(rep_path))
        bad = [r["id"] for r in rep if not r["columns_ok"]]
        f0 = max(r["frame0_is_rest_mm"] for r in rep)
        seam = max(c["loop_seam_mm"] for r in rep for c in r["clips"].values())
        nr = sorted((r["normals"]["against_mesh_deg"]["median"], r["normals"]["against_mesh_deg"]["p95"], r["id"]) for r in rep if "against_mesh_deg" in r.get("normals", {}))
        ntext = ""
        if nr:
            mid = nr[len(nr) // 2]
            ntext = (f" The normal textures decode to unit vectors. Against the normals Blender gives the imported rest mesh they differ by {mid[0]:.1f} degrees for the "
                     f"typical asset (median over its vertices; 95 % of vertices within {mid[1]:.0f}), the rest being UV seams, where the importer's split vertices get one-sided "
                     f"normals and the texture keeps the smooth one. Thin things are worst: `{nr[-1][2]}` {nr[-1][0]:.0f} degrees, `{nr[-2][2]}` {nr[-2][0]:.0f}.")
        check = (f"**Read back from the files** (`playback.py`, {len(rep)} assets): every vertex's `vat` u lands in a column of its texture and the texture is "
                 f"`verts` x `rows` for {'all of them' if not bad else 'all but ' + ', '.join(bad)}; frame 0 of the first clip differs from the .glb's rest mesh by at most "
                 f"{f0:.2f} mm; a clip's extra last row differs from the row it repeats by at most {seam:.2f} mm.{ntext}\n\n")
    with open(os.path.join(DST, "MOTION.md"), "w") as f:
        f.write(INTRO.strip() + "\n\n" + check + "## From the game camera\n\n" + "\n".join(play) + "\n## Every animated asset\n\n"
                f"Clips: frames (seconds at 30 fps), the ground one loop covers and the speed that makes, and `slide`: the largest speed of a planted foot over the ground in "
                f"cm per frame after adding the stride (the contract's limit is 1; the worst here is {worst:.2f}). A strip is one rendered frame with ten moments of every clip "
                "side by side, first clip at the front: walks in profile, standing clips turned to the camera. Every strip is rendered twice on the review stage "
                "(real grass, a low evening sun): close, and from the game camera at its far distance (150 m), which is where the game shows them. People also "
                "have a portrait from three metres, the nearest a player's camera comes.\n\n"
                "| Asset | What | Tris / verts | Clips | Verdict | Why | |\n|---|---|---|---|---|---|---|\n" + "\n".join(rows) + "\n\n" + NOT_GOOD_ENOUGH.strip() + "\n")
    docs.write_log(docs.sidecars())
    print(len(rows), "animated assets,", len(play), "playback frames ->", os.path.join(DST, "MOTION.md"))


if __name__ == "__main__":
    main()
