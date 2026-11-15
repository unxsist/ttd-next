# Weathering: how this world gets its history

Status: **version 1** (2026-11-13, the weathering lead). The language, the mask, the overlay
library, the mask baker and the Blender preview exist and are used in the review images in
`docs/art/review/weather/`. The recipe's numbers (`art/blender/weather/recipe.json`) have had two
rounds of tuning against renders and will need more as each area does its second pass: change the
numbers there, not the formulas here. Read `docs/art/style-bible.md`, "Real and alive, never
clean" first: this document is how that section is carried out.

## The idea in one page

Nothing in this world is unboxed. Every surface answers "what happened here?", and the answer is
always some mix of the same few things: **sun** fades and chalks, **rain** washes what it reaches
and stains where it runs off, **dirt** collects where rain cannot reach and where things touch the
ground, **smoke** settles from above, **water that stays** grows green things, **use** polishes,
scuffs and chips, and **iron** rusts wherever its paint gives up.

Weathering is made in two places that must give the same picture:

1. **In the engine**, as one layer in the master materials that every asset shares. It needs no
   authored texture per asset except one small **weathering mask** (`<id>_wmask.png`, baked
   automatically from the geometry at export). It is driven by three numbers per instance: `age`,
   `damp`, `soot`, plus a random seed, so the same house can be freshly painted or forty years old
   and no two instances match.
2. **In Blender**, as a preview material (`art/blender/weather/preview.py`) that runs the same
   recipe on the same mask and the same overlays, so the review renders show the weathered asset.

The generic layer gives every asset its base of believable age. It cannot tell a story that is
specific to one asset (a replaced plank, a patch of new tiles, a sagging ridge, a broken pane):
those are **authored per asset** in geometry and base textures. The list of what must be authored
is in "What the generic layer cannot do" at the end.

**The default age of this world is 0.5: clearly lived-in, still cared for.** The express engine
is the best kept thing on the map (0.25), the goods engine the worst (0.75). A ruin would be 1.0
and does not exist here.

## The rules of real weathering

These are the rules model builders and matte painters work by. Every formula below is one of them.

1. **Dirt is a deposit, wear is a loss.** Deposits (dust, soot, mud, streaks, moss) sit on top and
   are matt. Wear (chips, rubbed edges, polished metal) removes a layer and shows the one below.
   Never draw both with the same mask.
2. **Rain decides everything on a wall.** Faces the rain reaches are washed and stay closer to
   their own colour. Faces it cannot reach (under eaves, sills, canopies, running boards) keep
   every bit of dust and soot that lands. Where water is gathered and let go (the ends of a sill,
   a gutter joint, a fixing, the bottom of a band) it leaves a **streak that starts at that
   point and runs straight down**, strongest at the top.
3. **Gravity sorts it.** Soot and dust lie on upward faces. Mud and splash climb 30 to 60 cm from
   the ground and fade upward. Brake dust and ballast dust coat the lower third of a vehicle.
   Streaks run down, never sideways.
4. **Light dirt on dark things, dark dirt on light things.** Dust on a black smokebox is pale
   grey-brown; grime on cream plaster is dark. Weathering pulls every local colour toward the
   same earth tones (style bible: "dirt and weather pull local colours toward each other").
   A multiply-only dirt layer is the mark of a filter: it does nothing on dark paint and turns
   light walls muddy.
5. **Dirt kills gloss, use restores it.** A dusty surface is matt (roughness 0.8 to 0.95). A
   handrail, a rod face, a rail head, a step edge, a door handle is polished by hands, cloth and
   steel and is the brightest highlight on the asset. Oil and water are glossy and dark.
6. **Uneven, clustered, directional, layered.** Every layer is broken by a large soft pattern
   (metres) and a small sharp one (centimetres), is strongest where its cause is, and leaves calm
   areas. An even coat at any strength reads as a filter.
7. **Each material has its own way of ageing** (next section). Brick does not peel; paint does not
   grow lichen in five years; slate does not fade.
8. **A cared-for place.** Things are cleaned, oiled, repainted in turn. Wear from use and weather,
   not neglect: no holes, no collapse, no rubbish heaps. The image stays sharp.

## The weathering language, class by class

Strength is given at three ages: **0.2** (a few years, or recently repainted), **0.5** (the
default), **0.9** (the oldest thing in the village). "Order" is the order the effects appear in as
age rises. Classes are chosen from the material slot name (table in "Parameters").

### Painted locomotive and coach (`loco_paint`, `loco_black`, `coach_roof`)

Satin paint that is cleaned by hand as high as a cleaner can reach, and never underneath.

- **Where:** soot on the smokebox top, chimney, boiler top behind the chimney, cab roof and the
  whole coach roof. A pale dust film low on the frames, cylinders, steps, bogies and the lower
  body, fading out by waist height. Rain streaks down tender and coach sides from every
  horizontal band, beading, handrail and gutter. Dark wash in every panel line, rivet row and
  around every fitting. Paint rubbed thin on step edges, handrail stanchions, cab doorway, buffer
  heads and coupling hooks. Limescale (white) runs under the safety valves, injector overflow and
  washout plugs. Oil stain around axle boxes and on the motion.
- **Order:** dust film and loss of even gloss → soot on top → dark wash in recesses → streaks →
  fading of the big panels (green goes dull and slightly blue-grey, claret goes brown, cream goes
  dirty ivory) → chips on edges → rust in the chips.

| Age | Looks like |
|---|---|
| 0.2 | Out of the works last season. Gloss already uneven, dust on the frames, a little soot on the roof and smokebox, recesses just darker. The express engine lives here |
| 0.5 | In daily service. Clear dust skirt, streaked tender and coach sides, matt sooty roof, panels a little faded and blotchy, first rubbed edges on steps. Brass still bright where it is polished, dull in corners |
| 0.9 | Overdue for the paint shop. Paint flat and faded, heavy streaks, chips with rust on every exposed edge, thick dust below the waist. Still complete and working |

### Goods wagon (`wagon_timber`, with `iron` and `underframe`)

Unpainted or once-painted timber and black ironwork that nobody cleans.

- **Where:** planks bleach to silver-grey and differ board from board (single boards replaced:
  authored). Paint survives in the lee of ironwork and flakes off plank faces. Rust blooms on
  strapping, bolts, door runners and brake gear, and **rust runs down the planks below every
  fixing**. Thick dust and mud on the underframe and lower planks. Load dirt inside: coal dust in
  the coal wagon, white lime, ochre ore.
- **Order:** dust → plank tone variation → rust on ironwork → paint flaking → rust runs → bare
  grey timber.

| Age | Looks like |
|---|---|
| 0.2 | Painted and lettered-looking (no lettering), ironwork black, dusty underframe |
| 0.5 | Paint thin and patchy, boards of three or four tones, rusty strapping with short runs below, load dirt |
| 0.9 | Mostly bare grey timber with ghosts of paint, brown ironwork, long rust runs, mud to the floor line |

### Track and ballast (`track_trim`, `ballast`)

- **Where:** rail head polished bright (steel, roughness 0.25); rail sides, chairs and
  fishplates **rust-brown, matt**, the same brown dusting the ballast for 10 cm either side of
  each rail. Sleepers dark creosote when new, bleaching grey-brown, with oil-dark centres. **A
  dark stripe of oil, ash and cinder down the middle of the four-foot**, heavy where engines
  stand (stations, signals, sheds, water cranes) and light on the open line. Ballast pale and
  grey-brown at the shoulder, darker and browner between the rails, green at the outer edge
  where grass and weeds creep in. Unused sidings: rusty rail head, weeds between sleepers.
- **Order:** rust on rail sides (immediate) → brown ballast at the rails → oil stripe → sleeper
  bleaching → weeds at the shoulder → weeds in the four-foot (sidings only).

| Age | Looks like |
|---|---|
| 0.2 | New main line: clean pale ballast, dark sleepers, rust already on the rail sides, a faint centre stripe |
| 0.5 | The running line: brown-stained ballast near the rails, clear centre stripe, grey-brown sleepers, grass at the shoulder |
| 0.9 | A siding: ballast dark and earthy, sleepers silver-grey and cracked, rail head dull, weeds everywhere |

The centre stripe, the verge and the weeds are **ground** effects: they are made by the track bed
and terrain materials and by scattered plants, not by the rail and sleeper meshes (see "The
ground").

### Brick (`brick`)

- **Where:** soot-blackened at the top of chimney stacks and anywhere smoke passes. Dark, damp,
  green-tinged at the foot of the wall (rising damp to 0.5 to 1 m) and splashed with earth for
  30 cm. Streaks under every sill end, band course, coping, vent and bracket. Mortar joints darker
  than new where sheltered, washed pale where rain hits. White efflorescence (salt bloom) in
  blotches below parapets and copings. Individual bricks drift in tone; whole patches a little
  darker or redder. Moss in the joints of garden walls and on copings.
- **Order:** sooting and general darkening → streaks under sills → damp foot → efflorescence →
  moss in joints and on copings → spalled arrises.

| Age | Looks like |
|---|---|
| 0.2 | Warm and fairly even, joints pale, first shadow under the sills, chimney top darkened |
| 0.5 | Clearly two-toned: washed warm brick on exposed faces, darker under the eaves and at the foot, streaks under sills, black chimney top, green at the damp corner |
| 0.9 | Dark and blotchy, heavy streaks, salt bloom, moss on every ledge, soot well down the stack |

### Plaster and render (`plaster`)

The lightest surfaces in the village, so they show everything. The hardest class to keep from
turning to mud: keep the big face light and put the dirt where water goes.

- **Where:** grey-brown rain streaks under sills, eaves and wall ties. A dirty, green-grey damp
  band at the foot, with splashed earth. Tide-marked water stains below leaks. Fine cracks from
  the corners of openings. Limewash worn thin on exposed corners, the base coat showing. Under
  deep eaves the wall is cleaner in colour but dusty.
- **Order:** splash at the foot → streaks → blotchy toning → cracks → damp green → patches of
  lost limewash.

| Age | Looks like |
|---|---|
| 0.2 | Fresh limewash, slightly uneven, a dirty foot, first faint streaks |
| 0.5 | Warm and blotchy, clear streaks under every sill, a grey-green skirt, hairline cracks |
| 0.9 | Stained and patched, long streaks, green on the north side to window height, limewash gone at the corners |

### Dressed stone (`ashlar`)

Limestone weathers in two directions at once, and that contrast is its whole character.

- **Where:** faces the rain washes go **paler**; sheltered faces (under cornices, string courses,
  inside arch soffits, behind buttresses) grow a **grey-black crust** of soot and algae. Dark
  streaks below every projecting course; pale washed stripes between them. Lichen (grey, mustard)
  on sunny upper faces, moss on ledges and at the foot. Joints darker. The viaduct: black under
  the arches and on the soffit over the track, pale on the piers' weather side, green at the
  waterline.
- **Order:** crust in shelter → streaks under courses → lichen → moss on ledges → rounded arrises.

| Age | Looks like |
|---|---|
| 0.2 | Pale, joints visible, grey beginning under the mouldings |
| 0.5 | Two-toned: pale washed faces, dark sheltered ones, streaks under every string course, lichen spots |
| 0.9 | Strongly streaked black and pale, mossy ledges, lichen over a third of the upper faces |

### Rubble stone (`rubble`)

As dressed stone but rougher and more porous: more moss and lichen, less streaking (water is
broken up by the rough face), strong tone variation stone to stone, mossy tops on every field
wall, earth and green at the foot.

| Age | Looks like |
|---|---|
| 0.2 | Varied warm stones, pale joints, a little green at the foot |
| 0.5 | Lichen on a quarter of the stones, moss on the top and in the joints of the north side, dark foot |
| 0.9 | Half covered in lichen and moss, joints green, the top a moss cushion |

### Clay tile roof (`roof_clay`)

The biggest coloured shapes in the village: they must vary, or the village looks like a toy.

- **Where:** new tiles orange-red; old tiles brown-red to almost black-brown at the eaves where
  they stay wet longest. **Moss and lichen follow the tile courses**: lines of moss along the
  butt edges, thicker toward the eaves and on the north slope, lichen spots on the south slope.
  A dark soot fan below each chimney. A wash of pale streaks below lead flashings. Bird droppings
  along the ridge. Replaced tiles in a different orange (authored). Tiles tone-shift in patches
  of a square metre or so.
- **Order:** darkening and patchiness → soot below chimneys → lichen → moss at eaves and on the
  north slope → droppings on the ridge.

| Age | Looks like |
|---|---|
| 0.2 | Orange-red, already uneven, a darker band at the eaves |
| 0.5 | Brown-red and orange in patches, lichen-spotted, a green line of moss on the north slope's lower courses, soot fan below the chimney |
| 0.9 | Dark, a third green on the north side, lichen everywhere on the south, strong soot fan |

### Slate roof (`roof_slate`)

Slate does not change colour itself; what changes is what lies on it.

- **Where:** individual slates differ slightly in tone and sheen. Pale lichen spots; a green algae
  film on the north slope; moss only in the laps at the eaves. **Rust-brown runs below iron nails
  and ridge fixings, white runs below lead flashings and zinc ridges.** Soot near chimneys. When
  wet, slate goes dark and glossy: the damp number matters most here.
- **Order:** sheen variation → lichen → white and rust runs → algae film north → moss at eaves.

| Age | Looks like |
|---|---|
| 0.2 | Blue-grey, slates of two or three tones, clean |
| 0.5 | Lichen spots, pale runs below the ridge and flashings, a greenish cast on the north slope |
| 0.9 | Heavily spotted, green north slope, moss along the eaves courses |

### Painted timber (`paint_timber`)

Doors, window frames, barge boards, fences, canopy valances, signal box boarding, coach panels
of an older build.

- **Where:** paint chalks and fades on the sunny and rainy side, stays good under the eaves. It
  **fails first at the bottom of everything** (the foot of a door, the bottom rail of a window,
  the base of a fence post, the lower edge of every board) and on end grain, peeling in flakes to
  grey wood. Dirt in the board joints. Green algae at the foot of fences and north-facing
  boarding. Rust stains below hinges, latches and nail heads. White fences are never white:
  grey-green at the bottom, streaked from the top of every pale.
- **Order:** chalking → dirt in joints → streaks from nail heads and tops → flaking at lower
  edges → green at the foot → bare grey wood in patches.

| Age | Looks like |
|---|---|
| 0.2 | Sound paint, slightly dull, dirt in the joints, a dirty foot |
| 0.5 | Faded on the weather side, flaked along the bottom edges, rust weeps below hinges, green foot on fences |
| 0.9 | A third of the paint gone to grey wood, the rest chalky; still standing and straight |

### Bare timber (`timber`)

Sleepers, fence rails, barn boarding, wagon floors, tarred sheds, half-timbering.

- **Where:** tarred or creosoted wood starts near black-brown and **bleaches to silver-grey**
  from the top and the weather side; stays dark under eaves and where oil lands. End grain
  cracks. Green algae and moss on the north side and the tops of rails and posts, and where it
  meets the ground. Board-to-board tone differences are large.
- **Order:** tone variation → bleaching of exposed faces → green at the foot and on tops → moss.

| Age | Looks like |
|---|---|
| 0.2 | Dark, oily, boards of slightly different tones |
| 0.5 | Brown-grey, clearly bleached on top, dark in the lee, green at the foot |
| 0.9 | Silver-grey with dark streaks, mossy tops, green north face |

### Cast iron and steel (`iron`, `steel_run`)

Painted ironwork (railings, columns, lamp posts, water crane, footbridge, gutters and downpipes)
and working steel (rods, tyres, couplings, rail).

- **Where:** paint chips on every edge, bolt head and base, **rust in the chips and rust runs
  below them** onto whatever is underneath (the stone pier below a railing, the wall below a
  bracket). Rust blooms at the foot where water stands. Working steel is the opposite: **bright
  where it rubs** (rod faces, tyre treads, buffer faces, coupling links, lever handles), oily
  black-brown where it does not, never rusty on a running engine.
- **Order:** dulling → chips at the base and edges → rust in chips → runs → blooms.

| Age | Looks like |
|---|---|
| 0.2 | Sound paint, a little rust at the base and on bolt heads |
| 0.5 | Chipped edges with rust, short runs, dusty tops, bright wear where hands go |
| 0.9 | As much rust as paint on the weather side, long runs staining what is below |

### Brass and copper (`bright_metal`)

Polished where a cloth reaches (dome, safety valve cover, the outside of pipes), dull brown in
corners and at the back; copper goes brown-black near heat (the chimney cap) with a green trace
at joints. On buildings (door furniture, lamps) dull brown with bright wear on the handle.

### Glass (`glass`)

Never clean. A dust film that is thickest in the corners and along the bottom of each pane, rain
spots and runs from the top bar, a clean arc on locomotive spectacle plates. The film raises
roughness (the reflection goes soft) and lightens the pane; it must not hide the dark interior.
A cracked or replaced pane is authored.

### Cobbles and paving (`paving`)

- **Where:** dark, damp, mossy joints; setts polished pale and smooth along wheel and foot
  tracks; dung, straw and earth in the gutters; green in the corners nobody walks; a wet sheen
  and puddles in the low spots. Platform flags: a worn pale strip along the edge and at the
  doors, oil spots near the trolley stand, a green line at the foot of the wall.
- **Order:** dirt in joints → wear tracks → green corners → puddle hollows.

| Age | Looks like |
|---|---|
| 0.2 | Joints darker than the stones, a visible walking line |
| 0.5 | Clear pale wear tracks, green at the walls, a puddle after rain |
| 0.9 | Grass in the joints of the quiet half, deep polish on the busy half |

## The weathering mask (`<id>_wmask.png`)

One small texture per asset, baked from the geometry by `art/blender/weather/masks.py`, mapped
through its own UV layer named **`wmask`**: an automatic non-overlapping unwrap, added as the last
UV layer (`TEXCOORD_1` in the glb when the asset has one UV layer of its own; the sidecar's
`wmask.texcoord` says which). Linear data, not sRGB, RGBA 8 bit, 256, 512 or 1024 px chosen from
the surface area for about 50 px per metre (hero rolling stock about 50, a 15 m station about 22).
It holds only what the engine cannot compute for itself:

| Channel | Name | 0 | 1 | What it is, exactly |
|---|---|---|---|---|
| R | **grime** | open face | deep crevice, contact | Where dirt collects and stays: `1.25 x (1 - occlusion within 8 cm) + 0.7 x (1 - occlusion within 35 cm)`, an implied ground plane included. Panel lines, rivet rows, window reveals, tile laps, the corner where a wall meets a roof or the ground |
| G | **edge** | flat face, inside corner | sharp exposed edge | Where paint and patina are rubbed off: how far the normal rounded over 2 cm and over 6 cm leaves the true normal (the Bevel shader node), so it does not need dense geometry. The facets of a curved surface (under about 25 degrees) do not count, and inside corners are switched off by the 8 cm occlusion |
| B | **run-off** | no source above within 2.5 m | directly below a source | Where water runs. For each point, the distance **up the surface** to the nearest source of run-off, stored as `1 - distance / 2.5 m`: the engine knows both that there is a streak and how far down it the point is |
| A | **sky** | sheltered, never rained on | open to the sky | Can rain reach the point? Four rays, 12 m long, started 3 cm off the surface. On a wall they lean **outward from the face** by 4, 12, 26 and 40 degrees (rain strikes a wall only from its own side), so below an overhang of depth `o` the wall is fully sheltered for about `1.2 o`, half open at `2 o` and open again below `5 o`. On flat and gently sloping faces: one ray straight up and three leaning 24 degrees. Under a canopy or an arch everything is sheltered. Undersides are 0 |

What counts as a source of run-off:

- **On walls** (steeper than about 70 degrees): (a) a ledge, sill, band, fixing or bracket that
  sticks out 2.5 cm or more above the point, found by rays that travel up the wall 2.5 cm and 7 cm
  in front of it; (b) the top of the wall face itself (a coping, a parapet, the top edge of a
  tender or wagon side), found by a ray that travels up just inside the surface, and counted as
  30 cm further away than it is, because it is a weaker source than a ledge. Neither counts when
  a ray 25 cm in front of the wall is stopped as well: that is an eave or a canopy, which throws
  its water clear and shelters the wall instead (the sky channel says so).
- **On slopes** (roofs): something that stands at least 25 cm proud of the slope above the point:
  a chimney, a dormer, an upstand. The ray is lifted slightly so the courses of a tiled roof do
  not stop it.
- Flat tops and undersides have no run-off. Specks one or two texels wide (found on the edge faces
  of slates and boards) are removed, and gaps one or two texels wide are filled (a thin handrail is
  found by one texel's ray and missed by the next, which combed the streaks below it at the macro
  camera).

Notes:

- **Run-off is a distance, not a picture of a streak.** The streak itself comes from the overlay
  strip, sampled at `(horizontal position, distance below the source)`, so every streak starts
  exactly at its ledge and no two are alike.
- **Sky** is what separates washed faces from sheltered ones (rule 2). It also gates moss, algae,
  fading, streaks, and should gate snow.
- **Small parts borrow.** A loose piece under four texels across, or thinner than two texels on
  average (rivets, bolts, knobs, lining stripes, beading), gets no island of its own: all its
  corners take the mask coordinate of the nearest point on a larger piece, so a rivet weathers
  like the plate around it. Without this a locomotive's unwrap filled 18 % of the texture; with
  it 55 %.
- The mask is baked with the asset standing at its origin, upright. Assets are never tilted in
  the game by more than a few degrees, so "down" in the mask stays down.
- Moving parts get their own mask. Parts that spin (`wheelset`, `coupling_rod`, `connecting_rod`,
  `crosshead`, `rotor`) are baked with `spin=True`: run-off empty, sky open, no ground plane.
- The mask never replaces the ambient occlusion in the asset's own ORM texture or vertex colour.

### The baker

```python
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))   # art/blender
from weather import masks

info = masks.bake(ob, "house_cottage_a", out_dir)    # ob gains the UV layer "wmask"; writes house_cottage_a_wmask.png
```

`masks.bake(ob, asset_id=None, out_dir=None, *, size=None, px_per_m=56.0, max_size=1024,
ground_z=0.0, spin=False, quality=1.0, device=None, view=False, verbose=True)` returns the dict
for the sidecar's `"wmask"` entry (`file`, `size`, `uv`, `uv_index`, `px_per_m`, `coverage`,
`seconds`, `version`, `channels`, `mean`), or `None` when switched off with the environment
variable `TTD_WMASK=0`.

- **It cannot change the asset.** The unwrap and every bake run on a throwaway copy; the asset
  itself only gains (or has replaced) one UV layer, and the function compares vertices, material
  slots, material indices and every other UV layer before and after and raises if anything
  differs. The active and render UV layers are put back as they were.
- **Deterministic:** fixed Cycles seed, no time or random state; the run-off and sky rays are
  plain geometry.
- **Cost**, measured on the last full run (135 assets, four batches side by side on the CPU while
  other jobs rendered): median 2 s, nine in ten under 15 s, the slowest 24 s; 12 minutes of
  machine time for everything. The locomotive (61,000 triangles, 1024 px) 20 s, the station 11 s,
  a cottage 10 s, small props 1 s. Alone on the machine the big ones take about half that
  (locomotive 9 s: unwrap under 1, Cycles bakes 2 to 5, rays 3 to 5). The rays are a plain
  Python loop over the covered texels, so the cost follows the texture size, not the triangle
  count. `TTD_WMASK_DEVICE=GPU` moves the Cycles part to the RX card (through the shared GPU
  lock); the unwrap and the rays are CPU work either way. The islands are packed by their
  bounding boxes on purpose: Blender's convex and concave packers fill 0 to 6 % more and took 2
  to 77 s, slowest on the simplest meshes (a 24-triangle pier base: 82 s).
- `ground_z`: the implied ground for contact grime. Buildings, props, track: 0. Rolling stock:
  -0.17 (the sleeper tops under a rail top at 0). Moving parts: `None`.
- Call it **after modifiers are applied and before the export**, so the UV layer goes into the
  glb. The mesh keeps its own UV layer first; `wmask` is the last.
- `view=True` writes `<id>_wmask_view.jpg` (the four channels flat);
  `tools/buildpc/bl.sh weather art/blender/weather/maskview.py <id> --cpu` renders the four
  channels on the asset in 3D (`art/out/weather/masks/<id>_wmask_3d.jpg`), which is the way to
  judge a mask.

**For the plan, to hook into the shared export:** in `wb.export_asset`, after the
contract checks and before `export.export_glb`:

```python
from weather import masks
wm = masks.bake(ob, asset_id, os.path.join(export_dir(), category),
                ground_z=None if part else {"rolling": -0.17}.get(category, 0.0),
                spin=kind in ("wheelset", "coupling_rod", "connecting_rod", "crosshead", "rotor"))
if wm:
    wm.pop("path", None)
    side["wmask"] = wm          # the mask then lies beside the glb as <asset_id>_wmask.png
```

`export_asset` does not know today whether it is exporting a moving part or of which kind, so it
needs two new optional arguments (`part_kind=None`, or `wmask=False` to skip). Categories `life`
and foliage parts need no mask. Until then the batch tool does the same from the outside:

```sh
tools/buildpc/bl.sh weather art/blender/weather/batch.py <category|all> [id ...] [--force] [--cpu] [--view]
```

It reads `C:\ttd\export\<category>\<id>.glb` (never writes there) and writes
`C:\ttd\weather\export\<category>\`: the glb with the extra UV layer, `<id>_wmask.png`, and the
sidecar with its `"wmask"` entry. It checks that the triangle count, bounds, material list,
vertex colours and the first UV layer's range are unchanged and rejects the asset otherwise. An
asset whose source glb has not changed is skipped. `art/out/weather/wmask_<category>.json` lists
the numbers.

## The overlay library

Fifteen tileable overlays from GPT image (`art/2d/weather/<name>/overlay.png`, notes
beside it; `art/2d/weather/specs.py` holds the specs, `jobs.sh` runs them), each **the dirt
alone on a featureless card**, turned into masks on the build PC by `art/blender/weather/overlays.py`
(`tools/buildpc/bl.sh weather art/blender/weather/overlays.py`) into `C:\ttd\weather\overlays\`.
Index: `C:\ttd\weather\overlays\index.json`, copied to `art/2d/weather/index.json`. All masks are
linear, **1 = the effect is present**.

| Overlay | Covers | Tiles | Packed in | What |
|---|---|---|---|---|
| `grunge_blotch` | 4 m | both ways | `wx_macro` R | Soft blotchy grime: the large-scale unevenness of everything. Always sampled twice, at 4 m and at 11 m, so the tile never shows |
| `puddle` | 4 m | both ways | `wx_macro` G | Puddle shapes with a wet halo (ground only) |
| `soot` | 2 m | both ways | `wx_mid` R | Billowing soot and smoke deposit |
| `algae_damp` | 2 m | both ways | `wx_mid` G | Mottled damp and algae staining |
| `water_stain` | 2 m | both ways | `wx_mid` B | Dried water stains with tide-mark edges (also used, pale, as salt bloom on brick) |
| `cracks` | 2 m | both ways | `wx_mid` A | Fine crack network |
| `dust_speckle` | 1 m | both ways | `wx_fine` R | Fine dust film, specks and spatter: the close-range breakup |
| `paint_chips` | 1 m | both ways | `wx_fine` G | Chipped and flaked paint, hard-edged; used by threshold, so more appears with age |
| `oil_grease` | 1 m | both ways | `wx_fine` B | Oil blots, drips and smears |
| `bird_droppings` | 1 m | both ways | `wx_fine` A | White splats with short runs |
| `streaks_rain` | 2 m wide, 2 m tall | sideways only | `wx_strip` R | About fifty thin rain streaks hanging from the top edge |
| `streaks_leak` | 2 m wide, 2 m tall | sideways only | `wx_strip` G | Seven strong leak runs from points on the top edge |
| `mud_splash` | 2 m wide, 2 m tall | sideways only | `wx_strip` B | Mud and spatter standing on the bottom edge, gone by 1 m up |
| `moss_lichen` | 1 m | both ways | `wx_moss` RGB + A | Moss cushions and lichen rosettes **in colour**, with a coverage mask |
| `rust` | 1 m | both ways | `wx_rust` RGB + A | Rust blooms and pitting **in colour**, with a coverage mask |

Per overlay on the build PC: `<name>\mask.png` (and `color.png` for the two colour ones); packed for the
engine: `packed\wx_macro.png`, `wx_mid.png`, `wx_fine.png`, `wx_strip.png` (linear) and
`wx_moss.png`, `wx_rust.png` (sRGB colour, linear alpha).

How they were checked: each mask tiled 3 x 2 over a wall tone (`art/out/weather/overlays/
<name>_tile.jpg`), then in use on the proof renders at the far and near cameras. Two findings:
soft cloudy overlays (grunge, soot, algae, water stain) must be healed by a wide cross-fade,
because a minimum-error cut shows in them as a diamond at the tile corners; and the grunge's
darkest cores read as a repeating spot when tiled bare, so its mask is flattened above the 93rd
percentile and the recipe never uses it at one size alone.

## The recipe

`saturate(x)` clamps to 0..1; `lerp(a, b, t)`; `ss(a, b, x)` is smoothstep. Colours are linear
RGB. The implementation to read beside this is `art/blender/weather/preview.py`, function
`_wrap`: the same formulas, line for line. The numbers are in `recipe.json`.

**Inputs per pixel**

| Symbol | What |
|---|---|
| `C, r, m` | the asset's own base colour (after its vertex-colour tint), roughness, metallic |
| `P` | weathering position in metres: the asset's local position, plus a per-instance offset for things that move or stand alone, or the world position for pieces that chain (track, platforms, walls, fences, viaduct arches) so the dirt runs across the joints |
| `N` | world normal; `up = saturate(N.z)`, `side = 1 - abs(N.z)`, `sideish = 1 - ss(0.6, 0.98, N.z)` |
| `h` | height in metres above the asset's own ground (rail top for rolling stock) |
| `north` | `saturate(dot(N, north))`: how much the face looks away from the sun |
| `M` | the mask: `M.r` grime, `M.g` edge, `M.b` run-off, `M.a` sky; `shelter = 1 - M.a` |
| `age, damp, soot` | the instance's numbers, 0..1 |
| `k.*` | the class's numbers |

**Overlays** are sampled on the plane the surface faces most, at the real size they cover:

```
Gr  = grunge(P / 4)            Gr2 = grunge(P / 11 + 0.37)        macro = 0.55 Gr + 0.65 Gr2
Du  = dust(P)                  Ch, Oi, Bd, Ru, Mo at 1 m          So, Al, Ws, Cr at 2 m
u   = the horizontal coordinate along the face (P.y where the face looks along x, else P.x)
d   = (1 - M.b) * 2.5          distance below the run-off source, metres
St, Lk = streaks_rain(u / 2, 1 - d / 2), streaks_leak(u / 2, 1 - d / 2)      v clamped, u wraps
Mu  = mud_splash(u / 2, h / 2)                                               stands on the ground
```

**Age curves.** Each effect has its own onset: `e(a0, a1) = ss(a0, a1, age)`.

**The layers, in order**

```
1  instance  C *= (1 + k.inst (2 hash1(seed) - 1)) * (1 + w, 1, 1 - w),  w = 0.5 k.inst (2 hash2(seed) - 1)     no two roofs the same tone
   tone      C *= 1 + 2.4 k.var (0.6 Gr2 + 0.4 Gr - 0.38)                        no two walls alike
   fade      f = saturate(k.fade e(0.1, 0.9) (0.35 + 0.65 M.a) (0.25 + 1.5 macro))
             C = lerp(C, luma(C) * k.fade_tint, f)                               sun and rain work on the exposed faces, in patches

2  wash      g = saturate(1.6 k.wash e(0, 0.5) M.r (0.5 + macro))
             C = lerp(C, k.wash_col, 0.85 g)                                     dark, in the recesses
   film      d0 = saturate(k.film e(0.05, 0.7) (0.25 + macro) (0.15 + 1.1 shelter side + 0.45 up) (0.5 + 1.2 Du))
             C = lerp(C, k.dust_col, 0.7 d0)                                     little where rain washes, a lot in shelter and on tops

3  streaks   s0 = ss(0.02, 0.3, M.b) sideish e(0.05, 0.6) (0.25 + 0.75 M.a)
             runs  = 2.4 k.streak St (0.15 + 1.3 ss(0.2, 0.7, Gr))               in groups, with calm stretches between
             leaks = 1.8 k.leak Lk ss(0.3, 0.55, Gr2)                            only where the wall leaks
             beard = 0.55 k.streak M.b^2 (0.15 + 1.1 macro)                      the soft stain under every source
             st = saturate(s0 (runs + leaks + beard));   C = lerp(C, k.streak_col, st)
   stains    ws = saturate(1.5 k.stain e(0.15, 0.8) Ws (0.3 + macro));            C = lerp(C, C * (0.62, 0.56, 0.48), ws)
   salt      ef = saturate(1.5 k.efflo e(0.2, 0.8) Ws' M.a side);                C = lerp(C, (0.72, 0.70, 0.66), 0.55 ef)
   cracks    cr = saturate(2 k.cracks e(0.3, 1) Cr);                             C = lerp(C, 0.35 C, cr)

4  wear      t = k.wear e(0.15, 1)
             w = ss(1 - t, 1 - t + 0.12, 0.62 M.g + 0.5 Ch (0.35 + 0.65 macro) + 0.1 (Du - 0.2))
             C = lerp(C, k.under_col, w)                                         edges first, then chips spread into the face
   rust      ru = saturate(k.rust e(0.3, 0.9) w (0.5 + Ru.a) + 1.5 k.bloom e(0.35, 1) Ru.a (0.3 + 0.7 M.r + 0.4 macro))
             C = lerp(C, 0.8 Ru.rgb, ru)

5  damp foot a0 = saturate(1 - h / k.damp_h) ^ 1.5
             al = saturate(2 k.algae e(0.1, 0.8) (0.5 + damp) (1.7 Al + 0.25) a0 (0.45 + 0.55 north))
             C = lerp(C, C * (0.50, 0.56, 0.38), 0.8 al);  C = lerp(C, (0.09, 0.11, 0.06), 0.25 al)
   moss      field = (0.8 up^2 + 0.9 M.r up + 0.5 a0) (0.6 + 0.7 north) (0.3 + 0.7 M.a)
                     * 8 k.moss e(0.1, 0.75) (0.6 + 0.8 damp) (0.05 + 1.7 macro)
             clump = 0.12 + 1.25 ss(0.22, 0.6, Gr2)                               in colonies, with bare stretches between
             mo = Mo.a ss(0.30, 0.75, field clump);        C = lerp(C, 0.75 Mo.rgb, mo)

6  soot      near_i = saturate(1 - dist(P, source_i) / radius_i) ^ 1.3
             sootField = max over the sources of max(near_i, 0.9 M.b saturate(1 - dist / (2.2 radius_i)))
             amount = 1.6 soot k.soot_src sootField + k.soot_self e(0, 0.6) up
             so = saturate(amount (0.75 So + 0.6) (0.7 + 0.6 up + 0.4 M.r));     C = lerp(C, (0.020, 0.019, 0.018), 0.9 so)
   low dust  dl = saturate(1.3 k.dust e(0, 0.5) saturate(1 - h / k.dust_h)^1.6 (0.35 + 1.1 Du) (0.5 + macro))
             C = lerp(C, dust colour, 0.8 dl)                                    always the pale earth dust, even on dark classes
   splash    sp = saturate(1.6 k.splash e(0, 0.4) Mu side (0.2 + 1.5 macro));    C = lerp(C, k.earth_col, 0.7 sp)
   droppings bd = saturate(3 k.bird e(0.3, 1) Bd up^3 (0.3 + 2 M.g));            C = lerp(C, (0.82, 0.82, 0.78), bd)
   track     x = abs(P.x) across the track (classes with k.stripe, k.railrust, k.verge)
             stripe = k.stripe up (1 - ss(0.18, 0.62, x))                         oil and ash down the four-foot
             rr = saturate(k.railrust up (1 - ss(0.06, 0.30, abs(x - 0.75))) (0.5 + macro));   C = lerp(C, (0.16, 0.085, 0.045), 0.55 rr)
             vg = saturate(k.verge e(0.2, 0.9) ss(1.25, 2.1, x) (0.2 + 1.3 macro));            C = lerp(C, C * (0.55, 0.62, 0.36), 0.8 vg)
   oil       oi = saturate(k.oil (1.6 Oi + 0.2 M.r) (0.5 + macro) + stripe (0.30 + 0.9 Oi + 0.5 Gr))
             C = lerp(C, (0.014, 0.012, 0.010), 0.85 oi)

7  wet       wt = damp k.porous saturate(0.7 a0 + 0.4 M.r + 0.6 st + 0.3 al);    C *= lerp(1, 0.68, wt)

8  roughness dep = saturate(d0 + dl + 0.8 st + so + mo + sp + 0.5 al + ru)
             r = lerp(r, 0.92, dep)                                              deposits are matt
             r = lerp(r, k.under_rough, w (1 - ru));  r = lerp(r, 0.3, oi);  r = lerp(r, 0.5 r, wt)
             r = saturate(r + k.rvar (macro - 0.45))                             even clean paint has uneven gloss
   metal     m = lerp(m, k.under_metal, w);  m = lerp(m, 0, saturate(dep + ru))
```

Soot sources are the asset's `smoke` (radius 2.4 m), `chimney_*` (1.8 m) and `soot_*` (2.0 m)
anchors, at most four. Anything that stands in smoke and is not a chimney needs a `soot_*` anchor
(see "What the generic layer cannot do").

## Parameters

**Per instance** (set by the game):

| Name | Range | Default | Meaning |
|---|---|---|---|
| `age` | 0..1 | 0.5 | How long since it was built, painted or overhauled. `recipe.json`, `instance_age`, suggests a value per kind of thing (express engine 0.25, goods engine 0.75, coach 0.4, wagon 0.7, main line 0.45, siding 0.85, station 0.45, house 0.5, farm 0.65, church and viaduct 0.7); the game adds about +-0.12 per instance from its seed |
| `damp` | 0..1 | 0.3 | How wet the place is: raises algae, moss and the dark wet foot. Higher by water and in a wet season; 1 just after rain |
| `soot` | 0..1 | 0.5 | How much smoke its sources have made. Vehicles: rises with distance run, falls to 0.1 when cleaned at a shed |
| `seed` | any | per instance | Shifts every overlay, so two copies never match |

**Per class**: `art/blender/weather/recipe.json`, the one source both the Blender preview and the
Unreal material read. `defaults` holds every `k.*`; a class is its overrides. The class of a
material slot is chosen by the first matching rule of the `slots` table (a regular expression on
the slot name, optionally limited to a category):

| Slots | On | Class |
|---|---|---|
| `m_paint_black` | rolling | `loco_black` (smokebox, frames, tender top) |
| `m_paint_*`, `m_lining` | rolling | `loco_paint` (also coach panels) |
| `m_roof` | rolling | `coach_roof` |
| `m_wood` | rolling | `wagon_timber` |
| `m_hull_*` / `m_ship_*`, `m_box_*` | any | `hull_paint` / `ship_paint` (ships: painted steel; `nosnow_hull_under` is not weathered) |
| `m_timber_tar` / `m_timber_deck` | any | `tar` (tarred hull planking: stays dark) / `deck_timber` (scrubbed decks: no moss or algae) |
| `m_brass`, `m_copper` | any | `bright_metal` |
| `nosnow_steel` | any | `steel_run` (rods, tyres, buffers) |
| `nosnow_black`, `nosnow_wheel*`, `nosnow_*wheels` | rolling, carts | `underframe` |
| `glass_*` (not `glass_water`) | any | `glass` |
| `m_brick*`, `nosnow_brick` | any | `brick` |
| `m_plaster` | any | `plaster` |
| `m_stone_rubble` | any | `rubble` |
| `m_ashlar_trim` | any | `ashlar_trim` (copings, platform edges, string courses: as `ashlar`, little moss, since they are walked on or cleaned) |
| `m_stone*`, `m_ashlar*`, `m_limestone`, `nosnow_ashlar` | any | `ashlar` |
| `m_roof_clay` | any | `roof_clay` |
| `m_roof_slate`, `m_slate` | any | `roof_slate` |
| `m_track_ballast` / `m_track_trim` | any | `ballast` / `track_trim` |
| `m_cobble`, `m_road`, `m_paving` | any | `paving` |
| `m_paint*`, `nosnow_paint`, `m_enamel` | not rolling | `paint_timber` |
| `m_timber*`, `m_wood` | not rolling | `timber` |
| `m_iron`, `m_metal`, `m_rail_trim` | any | `iron` |
| `m_prop_*` | any | `prop` (a compromise: one slot holds several materials) |
| any other `m_*` | any | `matte` (the defaults) |
| `foliage_*`, `emit_*`, `m_person*`, `m_animal*`, `m_bark*`, `m_hay`, `m_coal`, interiors | any | not weathered |

**A slot name is now a weathering decision.** `m_paint` on a fence peels to grey wood; if the
thing is iron, name the slot `m_iron`. New materials should take one of the names above, or add a
rule to `recipe.json`.

## How to use it in a review render

```python
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))   # art/blender
from ttd import wb
from weather import masks, preview

info = masks.bake(ob, "house_cottage_a", wb.out())               # the mask of the object you just built
preview.apply(ob, age=0.5, damp=0.3, soot=0.5, seed=7, category="building", mask=info["path"], anchors=anchors)
wb.gamecam(ob, wb.out("house_cottage_a_weathered_near.jpg"), shot="near")
preview.remove(ob)                                               # the clean materials back, before the export
```

`preview.apply(ob, age=0.5, damp=0.3, soot=0.5, seed=0, category="building", mask=None,
anchors=None, ground=None, north=(0, 1, 0), classes=None, world=None)` wraps a copy of every
weathered material slot (the asset's own colour, roughness and metallic go in, the weathered ones
come out) and returns `{slot: class}`. `world=True` lays the overlays out in world space for
pieces that chain (default for the category `track`). `ground` is the height, in the object's
own space, that splash, damp and dust are measured from. Call `preview.remove(ob)` before
exporting: **the weathering is not baked into the export**; the engine does it.

On an exported asset (after `batch.py`): `ob, side = assets.load("house_cottage_a")`, then
`preview.apply(ob, category=side["category"], mask=side["wmask"]["path"],
anchors=side["anchors"])`. `assets.assemble(id)` loads an asset with its moving parts in place.

The scripts that made the review images:

```sh
tools/buildpc/bl.sh weather art/blender/weather/proof.py loco coach track cottage terrace station viaduct --cpu --far-ages=0.5
tools/buildpc/bl.sh weather art/blender/weather/scene.py --cpu
```

**Baking it into a hero asset.** Where the generic layer is not enough, author the difference in
the asset's own base colour, roughness and geometry (next-to-last section), and leave the generic
layer on top at its normal strength. Do not bake the generic layer itself into the textures: the
engine would then apply it twice.

## The ground

No single asset can carry what happens where things meet the earth. The scene test
(`scene.py`, `docs/art/review/weather/scene_*`) builds it by hand; the game needs it as rules.

**The track bed** (classes `ballast` and `track_trim`, already in the recipe, by the distance
`x` across the track):

- the **oil and ash stripe** down the four-foot (`k.stripe`), which the game should scale per
  track piece with a `traffic` number: 0.4 on a branch, 1.0 on the main line, 1.6 where engines
  stand (platform roads, signals, water cranes, shed roads), where it also gets oil blots;
- **rust-brown ballast** beside each rail (`k.railrust`);
- a **green, earthy shoulder** beyond 1.25 m (`k.verge`), rising with the track's age.

**The terrain material** needs to know what is near. One low-resolution world mask (1 m per
texel is enough; a runtime virtual texture or a render target the game draws when things are
built), four channels:

| Channel | What | The terrain does with it |
|---|---|---|
| R | nearness to a track bed edge (1 at the ballast, 0 at 3 m) | cess: thin dirty grass, cinders and earth for 1 m, then rough tall grass |
| G | nearness to a wall, fence, hedge or building foot (1 at the foot, 0 at 1.5 m) | a 30 to 50 cm skirt of bare damp earth at walls (splash), then uncut grass and nettles; this is also the contact dirt the style bible asks for |
| B | wear from feet, hooves and wheels: paths, gateways, yards, the ground around troughs, doors and platform ramps | grass → thin grass → bare earth (`soil_lane`) → mud, by threshold against the grunge overlay so the edges are ragged |
| A | lowness and wetness: yard hollows, cart ruts, the foot of slopes, by water | where B is also high: mud, then puddles: `wx_macro.G` (the puddle overlay) thresholded by this channel; water is dark, roughness 0.04, flat normal, with a wet halo |

**Scatter rules** (instanced meshes from the nature and prop exports):

- grass tufts and weeds along both ballast shoulders, one every 1.2 to 1.8 m, in two ragged rows;
  between the sleepers as well on track older than 0.7 (sidings);
- tufts, nettles and flowers along every fence, wall and hedge foot on the side nobody walks, one
  every 0.5 m, thicker in corners;
- a few tufts at the foot of every building wall away from doors; none on worn ground (B high);
- clutter by site: barrels, crates and sacks by goods doors; churns, trunks and trolleys on
  platforms; a barrow, a woodpile, a trough and a handcart in yards; never on a grid, always
  turned a few degrees, always touching a wall or each other.

## Engine specification (for the Unreal engineer)

One material function, `MF_Weathering`, called last in every opaque master material (`m_`,
`nosnow_`) and, with the short class `glass`, in the glass master. It takes the material's base
colour, roughness and metallic and returns the weathered ones. Normals are not changed.

**Textures**

| Texture | From | Settings |
|---|---|---|
| `WxMask` (per asset) | `<id>_wmask.png` beside the glb | linear (sRGB off), compression Masks or BC7, mips on, UV channel = the sidecar's `wmask.texcoord` (1 for nearly everything) |
| `wx_macro`, `wx_mid`, `wx_fine` | `C:\ttd\weather\overlays\packed\` | linear, BC7, mips, wrap |
| `wx_strip` | same | linear, BC7, mips, **wrap in U, clamp in V** |
| `wx_moss`, `wx_rust` | same | sRGB colour with a linear alpha, BC7, mips, wrap |

`index.json` there lists which channel is which overlay and the real size each covers.

**Per asset** (the material instance the importer makes for each asset; it needs one anyway for
the mask): `WxMask`; `WxGround` (metres above the asset's origin of the ground it stands on: 0 for
most things, the rail-top offset for vehicle parts, the sidecar's `bounds.min.z + 0.12` for pieces
whose origin is not on the ground, such as viaduct arches; pieces that meet the terrain at
different heights per placement need it per instance instead, or the whole pier reads as "at the
damp foot" and turns dark and green, which is what the first viaduct render did);
`WxSoot0..3` (xyz in the asset's local metres + radius, from the sidecar's `smoke`, `chimney_*`
and `soot_*` anchors; radius 0 = unused); `WxWorldSpace` (static switch: on for track, platforms,
walls, fences, bridge and viaduct pieces). **Per class** (from `recipe.json`, by the slot table):
all `k.*` scalars and colours. Generate the instances from `recipe.json` with editor Python; do
not retype the numbers. **Per instance**: four floats of custom primitive data (or per-instance
custom data on instanced meshes; both work with Nanite): `age`, `damp`, `soot`, `seed`. Global
(a material parameter collection): `WxNorth` (the horizontal direction away from the sun),
`WxDampGlobal` (added to every `damp`: weather and season), `WxAgeBias`.

**Per pixel**

```
Pl  = local position in Blender metres (the importer's axis mapping; the same space the sidecar anchors are in)
P   = WxWorldSpace ? world position in metres : Pl + 7 * frac(seed * (0.137, 0.211, 0.073))
Nl  = local vertex normal;  N = world vertex normal (not the normal-mapped one: cheaper, and steady)
uvP = abs(Nl.z) largest ? P.xy : (abs(Nl.x) > abs(Nl.y) ? P.yz : P.xz)       one projection, no triplanar blend
u   = abs(Nl.x) > abs(Nl.y) ? P.y : P.x
h   = Pl.z - WxGround
M   = WxMask(TexCoord[wmask])
```

Samples (10 with everything on): `WxMask`; `wx_macro(uvP / 4)` and `wx_macro(uvP / 11 + 0.37)`;
`wx_mid(uvP / 2)`; `wx_fine(uvP)`; `wx_strip(u / 2, 1 - d / 2)` for the two streak channels and
`wx_strip(u / 2 + 0.17, h / 2)` for the mud; `wx_moss(uvP)`; `wx_rust(uvP)`. Then the recipe above,
unchanged. (The preview offsets the leak strip by 0.31 in `u` and samples the water stain a second
time for the salt bloom; in the engine use the same sample for both and accept the difference.)

**Static switches per class**, so nobody pays for what a class does not use: `WxMoss` (off when
`k.moss = 0`: all rolling stock, glass, iron), `WxRust` (on only for `iron`, `loco_*`,
`wagon_timber`), `WxStreaks`, `WxSplash`, `WxTrack` (the three track terms), `WxPlaster` (stains
and cracks), `WxSalt`.

**Cost.** Per pixel, not per triangle (Nanite shades in screen space): about 10 texture samples
and 150 to 200 instructions for a wall with everything on, 6 samples for a locomotive panel.
Texture memory: the six shared textures are about 8 MB together; a 1024 mask is 1.4 MB with mips,
a 512 one 0.35 MB. Ask the importer to take masks of everything but hero rolling stock and big
buildings down one mip (most of the mask is low frequency), which makes 300 assets about 120 MB,
all streamable. At gameplay distance the fine pack contributes nothing: fade `Du`, `Ch`, `Bd` and
the strip's fine runs out between 250 and 400 m from the camera (or drop them in the low
material quality level) and keep the macro terms, the beard, the soot, the moss and the track
stripe, which are what read from far away.

**Order with the other shared layers:** asset → vertex-colour tint → **weathering** → season
tint → wetness from rain (it may reuse `wt`) → snow (which should use `M.a`, the sky channel, so
snow does not lie under canopies). Moving parts that spin use the mask's R and G only (their
masks have B = 0 and A = 1).

**To build, in order:** (1) the importer: read `wmask` from the sidecar, import the PNG with the
settings above, bind the UV channel, set the per-asset parameters; (2) `MF_Weathering` with the
macro terms only (tone, fade, wash, film, low dust, soot) and check it against
`docs/art/review/weather/` at the same ages; (3) streaks, wear and rust, moss and algae;
(4) the track terms and the terrain mask; (5) the per-instance numbers from the simulation (age
from build date, soot from distance run, damp from season and weather); (6) scatter rules.

## What the generic layer cannot do

It knows geometry, height, direction and a few numbers. It does not know what a thing is for.
Author these per asset in the second pass, in geometry and base textures, and leave the generic
layer on top.

**Every area**

- Check the slot names against the class table: the class is chosen by the name.
- Give water something to run from: model sills, drip moulds, gutter brackets, downpipe shoes,
  hinges, bolt heads and lamp brackets at 2.5 cm or more proud of the wall, and the run-off
  channel will streak below them by itself.
- Add `soot_*` anchors wherever smoke passes that is not a chimney: under a canopy over a
  platform road, on a footbridge soffit and a tunnel mouth, above a smithy door, on a coal stage.
- Variation between repeated units (boards, tiles, bricks, stones, panes) is the base texture's
  and the geometry's job: the generic layer's smallest patch is about 30 cm.

**Rolling stock**

- Limescale runs from the safety valves, injector overflows, washout plugs and the tender filler;
  the scorched, rust-brown paint low on the smokebox door and the chimney base; a wiped arc on
  the spectacle glass.
- Brightwork that hands and cloths polish (handrails, rod faces, buffer heads, coupling links,
  cab fittings) must be on `nosnow_steel` or `m_brass` slots, not paint slots, or it will dull
  and chip like paint. Today the handrails are paint.
- Coal dust and spilt coal on the tender top and footplate; a scuffed, oily cab floor.
- Wagons: single replaced planks in a newer tone, load residue inside (coal dust, lime, ore),
  patched roofs on vans, chalk-pale wear on door edges.
- Wheels and rods spin, so they get no streaks and no shelter from the mask: paint the rusty
  wheel faces, the polished treads and the oily rod bosses into their base textures.

**Track**

- Sleeper-to-sleeper variation (one in eight paler, split or newly replaced), oil-black slide
  chairs at points, a rusty rail head on sidings (a second trim variant), ash and cinder heaps at
  shed roads and water cranes, the worn patch where the lamp man walks.
- Weeds are geometry (scatter), not material.

**Railway buildings**

- The platform edge: a pale worn strip along the coping and at the doors, the white edge line
  worn through; oil spots at the trolley stand; a green line at the foot of the wall.
- Valances and canopy columns over the track: soot from below (needs the `soot_*` anchors).
- The viaduct: the waterline on the piers (a green and dark band at river level, which only the
  scene knows), white lime runs from the deck drains (model the drain spouts and the run-off
  finds them), soot under the arch over a road or a line.
- Signal box, goods shed: paint failing first at the bottom of doors, steps worn in the middle.

**Village**

- Roofs: replaced tiles in a newer orange, slipped slates, a sagging ridge, a lead-flashed
  chimney with pale runs (model the flashing proud), a ridge with a few missing bedding fillets.
  These are what make a roof read as old from 150 m; the generic layer only tones and mosses it.
- Walls: a patch of newer render, a bricked-up opening, a tie plate with its rust run, ivy and
  creeper as geometry, a dark smoke stain above a forge or bakehouse door.
- Joinery: paint gone at the bottom rail of doors and sashes (the generic wear follows edges and
  chips, not height), a cracked or newer pane, a door of another colour.
- Each house needs its own age: give every house export a suggested `age` in its sidecar
  (cottage 0.6, villa 0.3, barn 0.8) so a street is not evenly old.

**Nature**

- Bark is not weathered by this layer: trunks need their own moss rule (the north side and the
  first metre) in the tree material. Rocks take the `ashlar` class if their slot is
  `m_limestone`; boulders by water want the `rubble` class (more moss): rename the slot.
- Bare, root-worn earth under trees, leaf litter under hedges and fallen blossom are ground
  rules, not asset weathering.

**Props and figures**

- The `m_prop_life_*` slots hold timber, iron and paint in one material, so the class `prop` is
  a compromise. Split the props that matter (barrels: hoops on `m_iron`; churns: `nosnow_steel`;
  carts: `m_timber` + `m_iron`) and they weather properly.
- Wear where things are handled: trolley handles, bench seats, pump handles, the lip of a trough.
- Figures and animals are not weathered and should not be.

## What I learned making it

- **The first version was a filter.** Every layer at a moderate strength over everything gave a
  cottage that was simply 10 % darker and greyer, with a grey fence. What made it read as real
  was taking strength *away* from the even terms (film on rain-washed faces, fading) and giving
  it to the few things with a cause and a shape: the beard under a sill, the soot at the stack,
  the dust skirt, the dark foot, moss in the laps.
- **The far camera decides the big numbers.** At 150 m a locomotive with correct-looking
  close-up fading and dust had lost its green. Large-area desaturation is what turns a world to
  mud; local dark and matt accents are what give it depth. Tune fading and film at the far
  camera, streaks and chips at the near one.
- **Dark things need light dirt and matt soot, not grey.** Fading a black smokebox toward grey
  made it look plastic; a dark matt film plus pale dust low down made it look like iron.
- **Run-off as a distance is worth its channel.** Streaks that start exactly at a sill and stop
  where the next ledge takes over are the single most convincing thing in the near shots, and no
  screen-space or world-space trick gives them.
- **The sky channel took three tries.** Ambient occlusion about the vertical does not work on
  walls (half of its rays start inside the building). Rays leaning in fixed directions do not
  either: one that leans along a wall stays under its cornice for ever, so every wall below an
  eave read as half sheltered to the ground, and the whole viaduct went black. Rays that lean
  outward from the face give what a wall really has: shelter that fades with depth below the
  overhang.
- **Automatic unwraps choke on detail.** Rivets, lining and beading need to borrow texels, or a
  third of the mask is margins around rivets. That, not a cleverer packer, is what took the
  locomotive from 18 % to 55 % fill; the clever packers only cost time.
- **What is still weak:** see `docs/art/review/weather/README.md`.
