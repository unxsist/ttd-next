#!/usr/bin/env python3
"""Writes docs/art/review/track/README.md from the sidecars (triangles, sizes) and the verdicts below. Run on the small machine:
    python3 art/blender/track/write_readme.py
The verdicts are the artist's own, after looking at every render in the folder against the key art and the concept."""
import json
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
OUT = os.path.join(ROOT, "docs", "art", "review", "track")

# asset id: (verdict, why, review images)
V = {
    "track_panel_a": ("good; premium is close at play distance, not in the tightest close-up",
                      "Reads as fine-scale bullhead track at every zoom: bright rail head over rust-brown web, cast chairs with ribs, bolts and oak keys, sleepers with real grain and split ends, "
                      "ballast with a shoulder and loose top stones. Lived in as far as the mesh can carry it: an oil-and-ash stripe down the four-foot, rust dust beside the rails, uneven stone, "
                      "oil-dark sleeper centres, a damp green-brown outer edge (`track_weather_preview_*`; the other plain-line images predate the stains). The stains are restrained, "
                      "open-line strength, and I have only seen them in two preview frames. Missing for the rewritten look: weeds and grass at the shoulder, a weathering mask. Weakest in "
                      "`track_plain_09_detail` (5 m away, closer than the game's macro shot): there the ballast's stones come from a normal map derived from the swatch and look crumpled "
                      "rather than cut, and the rail head is an even band with no wheel-burnished streaks.",
                      "track_weather_preview_01, 02; track_plain_01_far .. 10_sheet"),
    "track_panel_b": ("as `a`", "Narrower, darker, more skewed sleepers and less worn chairs. Next to `a` the difference is visible but stays subtle, as asked.", "track_plain_*"),
    "track_panel_c": ("as `a`", "Carries the rail joint: a 7 mm gap, two fishplates, four bolts with square nuts outside and round heads inside. A nice find at macro distance.", "track_plain_09_detail"),
    "track_panel_8m": ("good", "The same line with twelve sleepers of its own and a coarser bed along Y (it is the cheap panel). Its rail joints are 8 m apart, a little short.", "track_plain_06 .. 08 (the last 8 m of the curve)"),
    "track_bed_2m": ("good", "The bed alone, with the same stains. Shoulder, crown and edge read well; the close-up weakness of the ballast is all here.", "track_junction_02"),
    "track_rails_2m": ("good", "Rails and chairs as in the panels.", "-"),
    "track_rail_bare_2m": ("good", "One bare rail for junction work.", "track_junction_02"),
    "track_sleeper": ("good", "One sleeper with chairs, for rigid instancing on tight curves.", "track_junction_02"),
    "track_sleeper_long": ("good", "A 4.2 m timber; plain, and darker than the sleepers because it is 0.30 m wide with deeper shadow sides. No chairs.", "track_junction_02, 05"),
    "track_chair": ("good", "A single chair with key and four bolts.", "track_plain_09_detail"),
    "track_panel_deck_2m": ("good", "The plain line in a full-width ballast trough for the viaduct (4.4 m between the parapets). Its edges are plain vertical faces that rely on the parapets (stand-ins in the render).", "track_panel_deck_2m_*"),
    "track_panel_platform_2m": ("good", "No shoulder on the platform side; the ballast meets the platform wall cleanly.", "track_panel_platform_2m_*"),
    "track_panel_platforms_2m": ("good", "The same with no shoulder on either side. Not rendered on its own.", "-"),
    "track_point_blades": ("good, not premium", "Reads as a set of points from the near camera: two planed blades, stretcher bars, drive rod, slide chairs. Simplified: the blades are straight, there are no heel "
                                                "blocks or tie bars, and the thrown position is the mirror image rather than an animation. Clean: no oil on the slide chairs.", "track_junction_01 .. 03"),
    "track_frog": ("good, not premium", "A recognisable common crossing: planed vee, wing rails with their knuckle and flare, distance blocks, bolted base plates. One angle only (16 degrees); "
                                        "the nose is a plain wedge and the base plates are slabs, not crossing chairs.", "track_junction_05, 06"),
    "track_check_rail_2m": ("good", "A brown, unpolished check rail with flared ends on three brackets.", "track_junction_04"),
    "prop_rail_signal_semaphore_a": ("good in form; not yet under the rewritten look",
                                     "The best of the furniture in shape: it reads from the far camera by silhouette and colour (red arm, white band, white post on a black foot, ball-and-spike finial), "
                                     "and close up the spectacle with its red and green glasses, the lamp with its brass top, ladder, down rod in brass guides and balance weight are all there. "
                                     "Against its concept turnaround the parts and proportions agree. But it is freshly painted from top to bottom: no rain streaks on the post, no soot over the lamp, "
                                     "no rust runs from the ironwork, no worn paint on the ladder.", "prop_rail_signal_semaphore_a_*"),
    "prop_rail_buffer_stop": ("good in form; not yet under the rewritten look", "Clear red beam with black straps and a lamp on bent-rail frames. The frames read a little like sled runners from above. "
                                                                              "The beam has no buffer marks, the rails no weeds round their feet.", "prop_rail_buffer_stop_*"),
    "prop_rail_water_crane": ("good in form; not yet under the rewritten look", "A handsome green column with brass bands, a brass wheel and a leather bag; the silhouette is right. The bag is a plain tapered "
                                                                              "tube, the arm does not swing, it has no plinth, and there is no lime and rust where water runs and drips.", "prop_rail_water_crane_*"),
    "prop_rail_telegraph_pole": ("good", "Pole with a slight lean, two cross-arms, braces, eight white insulators, zinc cap. Creosoted timber forgives the lack of weathering more than paint does.", "prop_rail_telegraph_pole_*"),
    "prop_rail_fence_8m": ("good", "Four leaning, pointed posts of different thickness and six sagging wires; tiles. Deliberately modest. Wants grass and nettles along it from the terrain.", "prop_rail_fence_8m_*"),
    "prop_rail_milepost": ("not yet", "A white post with a blank two-faced head. Without figures (no text allowed) it is hard to read as a milepost, and it is spotless.", "prop_rail_milepost_*, prop_rail_gradient_post_*"),
    "prop_rail_gradient_post": ("good in form; not yet under the rewritten look", "White post, one arm level and one falling, black tips: reads as what it is even blank. Spotless.", "prop_rail_milepost_*, prop_rail_gradient_post_*"),
    "prop_rail_hut": ("good", "The most lived-in of the props: old sleepers stood on end, each its own board in its own weathered shade, tarred roof with battens, green plank door with a step, "
                              "white window, red brick chimney with a pot, a shovel and a pick by the door. Still wants soot on the chimney top, moss on the roof, damp at the foot, and something "
                              "behind the window.", "prop_rail_hut_*"),
    "prop_rail_crossing_deck": ("good, not premium", "Traffic-worn baulks between and outside the rails with bolt heads, stone ramps and kerb timbers. The ramps are flat planes of ballast texture; "
                                                     "no ruts, no dung, no worn tracks where wheels cross.", "prop_rail_crossing_deck_*, prop_rail_crossing_gate_*"),
    "prop_rail_crossing_gate": ("good in form; not yet under the rewritten look", "White five-bar gate with brace, black hinge straps and a red disc on a capped post. Reads at once; freshly painted.", "prop_rail_crossing_deck_*, prop_rail_crossing_gate_*"),
    "prop_rail_point_lever": ("good", "Weighted lever on a cast stand over two tarred timbers, with its rod. Small but legible; the white weight is the accent.", "prop_rail_point_lever_*"),
}
MOVING = {"prop_rail_signal_semaphore_a_arm", "prop_rail_crossing_gate_leaf", "prop_rail_point_lever_arm"}


def side(asset_id):
    for cat in ("track", "prop"):
        p = os.path.join(ROOT, "art", "export", cat, asset_id + ".json")
        if os.path.exists(p):
            with open(p) as f:
                return json.load(f)
    return None


def size(s):
    lo, hi = s["bounds"]["min"], s["bounds"]["max"]
    return " x ".join(f"{hi[i] - lo[i]:.2f}" for i in range(3))


lines = []
for asset_id, (verdict, why, images) in V.items():
    s = side(asset_id)
    if not s:
        lines.append(f"| `{asset_id}` | not exported | | **{verdict}** | {why} | {images} |")
        continue
    tris = s["tris"]
    extra = [p["mesh"] for p in s.get("parts", [])]
    for e in extra:
        se = side(e)
        if se:
            tris = f"{tris} + {se['tris']}"
    lines.append(f"| `{asset_id}`{' (+ moving part)' if extra else ''} | {tris} | {size(s)} | **{verdict}** | {why} | {images} |")

text = f"""# Track: review

The permanent way and the lineside furniture, from the game camera (`wb.gamecam`: spring sun from the west-south-west,
long lens, grass, a 1.7 m figure). How the parts go together is in [`track-system.md`](track-system.md).

![Everything together](track_family.jpg)

The target was the game-camera concept `art/2d/track/concept_macro/concept_track_macro.png` and the key art.

![The plain line, macro](track_plain_04_macro.jpg)
![The plain line on a 14 m curve](track_plain_07_curve_mid.jpg)

## State of the hand-over (read this first)

Much of the last hour of this session went to waiting for the shared GPU on the build PC, so the order of things is not
the tidy one. What is where:

- **Everything on the build PC is the current generator's output**: track parts in `C:\\ttd\\export\\track` (built 2026-11-13
  00:37 to 00:48, one run, **with the stains of a running line**), lineside furniture in `C:\\ttd\\export\\prop`
  (`prop_rail_*`, built 00:30, with the last round of extras). The sidecars in `art/export/` are from the same builds.
- **The pictures are not all of that build.**
  - `track_weather_preview_01_near` and `_02_macro` show the stained plain line as exported, from the new default
    camera (the preview itself has no baked occlusion; the exports do).
  - `track_plain_*`, `track_junction_*`, `track_panel_deck_2m_*` and `track_panel_platform_2m_*` were rendered an hour
    earlier from the **clean** build with the first plan's camera and sun. Geometry, textures and tiling are the same;
    only the stains are missing from them.
  - `prop_rail_*` frames are the current props with the new camera (their fronts, toward -Y, are now in soft shade).
  - The two family shots are from 23:39: clean track and the props before their last round (pale hut roof, plain
    finial on the signal).
- **To make the pictures match:** `tools/buildpc/bl.sh track art/blender/track/build_all.py` (about ten minutes when
  the GPU is free), then `art/blender/track/publish_review.sh` and `python3 art/blender/track/write_readme.py`. If a
  rebuild of the track parts is interrupted, run it again to the end: all of them have to come from the same run, or
  a stained panel sits next to a clean one.
- `--noweather` builds the clean line of the first plan.

## Verdicts

**These assets were built to the first plan, which asked for a clean, well-kept line.** I learned of the change
with forty minutes left and spent them on the plain line, the surface the camera follows: its stains are in the
meshes now. The lineside furniture is still freshly painted, and I have marked it so. Nothing here has a weathering
mask (`<id>_wmask.png`) yet.

My own judgement, after looking at every image here:

| Asset | Triangles | Size x, y, z (m) | Verdict | Why | Images |
|---|---|---|---|---|---|
{chr(10).join(lines)}

## Against the concepts

Three concept images were made (`art/2d/track/concept_*`). The track concept came first and set the palette and the
parts: rust-brown rail with a bright head, tan keys, dark grained sleepers, grey-brown stone. The signal turnaround and
the lineside game-camera concept were made **after** the props were modelled, late in the session, so they served as
a check and not as a starting point. What the check says: the parts, proportions and colours agree; the concepts are
richer in three ways the models are not yet: brass and bright accents everywhere, a little clutter and a base under
everything (plinths, steps, tools), and materials with more tonal variety inside one surface. I took the cheap part of
that (ball-and-spike finial, iron shoe, brass guides and lamp top on the signal; brass bands on the crane; a step and
tools at the hut) and left the rest for a second pass.

## What the images are

- `track_plain_01_far` to `_05_low`: a 24 m run of mixed panels (`a b a c b a b b c a b a`): far (150 m), mid (70 m),
  near (30 m), macro (12 m), and low along the rails the way the departure shot sees them.
- `track_plain_06` to `_08`: the same panels bent the way the game bends them: 6 m straight, then a 14 m radius.
- `track_plain_09_detail`: the rail joint from 5 m. Closer than the game goes; it is there to judge chairs, keys,
  bolts and fishplates, and it shows where the ballast stops being convincing.
- `track_plain_10_sheet`: the rig's critique sheet of `track_panel_a`.
- `track_junction_*`: the junction parts placed on a straight piece of line with long timbers (blades, check rail),
  and the crossing on its own timbers. They are dressing: the turnout's geometry is the renderer's.
- `track_panel_deck_2m_*`, `track_panel_platform_2m_*`: with grey stand-ins for the parapets and the platform.
- `prop_rail_*`: each prop far (150 m) and near (30 m); tall ones far, mid (70 m) and the top from 13 m; small ones
  also macro (12 m). `prop_rail_signal_semaphore_a_04_sheet`: the rig's critique sheet of the signal (previous build).
- `track_weather_preview_01_near`, `_02_macro`: the stained plain line.
- `track_family.jpg`, `track_family_close.jpg`: everything together at 23:39 (clean track, props before their last
  round).

## Checks

- Geometry report on `track_panel_a` (`lib.report`): pass on all 14 checks. Two thresholds were set in the plan and
  not met by changing the mesh: `mirror_min` 0.0006 instead of 0.0015 (a track panel is mirror-symmetric by nature;
  its variation is in sleepers, chairs and stones) and `gap_m` 12 mm.
- Tiling: every 2 m and 8 m part shares one cross-section and one set of end rows (positions, UVs, vertex colours),
  so any order tiles. The 24 m run and the curve are built from the exported meshes in mixed order and show no joint.
- Every export passed `wb.export_asset` (strict). Three props are exported with `ground=False` because their origin
  is at the base of the post, not at the footprint centre: see below.

## Weathering: what is there and what is not

- **In the track meshes (vertex colour, so it needs no setup in the engine):** on the bed, uneven stone colour, a dark
  stripe of oil and ash down the four-foot at open-line strength, rust dust about 10 cm either side of each rail,
  darker stone between the rails than at the shoulder, a damp green-brown outer edge; on the sleepers, oil-dark
  centres and rust under the chairs, each sleeper its own amount; loose stones take the stain of where they lie. It
  all repeats with the 2 m tile, so the panels still meet.
- **Not there:** weeds and grass at the shoulder and between the sleepers of sidings (no plant geometry or foliage
  texture in this kit: scatter them from the terrain side); a heavier stripe where engines stand (the bed material
  should darken the four-foot near stations, signals and water cranes); puddles; the weathering mask and its `wmask`
  UV layer on every asset; any wear, soot, rain streaks or rust runs on the lineside furniture.

## Where this departs from the contract or the plan

- **Origins.** `prop_rail_signal_semaphore_a`, `prop_rail_water_crane` and `prop_rail_point_lever` have their origin
  at the base of the post, column or lever, not at the centre of the footprint (ladder, arm and rod reach out to one
  side). They are placed by that point in the world, so this seemed the useful reading.
- **Moving parts** that turn between two angles (signal arm, gate leaf, lever arm) are listed as kind `rotor` with
  `rest_deg` and `clear_deg` / `swing_deg` / `thrown_deg`: the contract's `rotor` only spins.
- **Shared textures.** Each `.glb` embeds the texture sets it uses, as the contract says; the sets are identical
  across files (two for track parts, one for props). The importer should keep one copy of each.
- **Asset log.** Written to the working notes (the plan) rather than `docs/ASSETS.md` (the contract).
- **Extras not in the task list**, because junctions cannot be built without them: `track_chair`,
  `track_rail_bare_2m`, `track_panel_platforms_2m`.
- **Camera and sun.** The plain-line, junction, deck, platform and family images were rendered with the view and sun
  of the first plan (camera just west of south, sun in the west-south-west); the prop frames and the weathering
  preview with the new default (camera in the south-west, sun in the west-north-west).
- **Sleeper spacing** is 0.667 m (three per 2 m), a little closer than the real 0.76 m; rail joints in the 8 m panel
  are 8 m apart where 9 to 13 m would be right.
"""
os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "README.md"), "w") as f:
    f.write(text)
print("wrote README.md with", len(lines), "rows")
