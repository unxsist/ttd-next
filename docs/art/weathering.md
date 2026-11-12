# Weathering: how this world gets its history

Status: **first draft** (2026-11-12, the weathering lead). The language and the mask definition are
settled; the recipe numbers are being tuned against renders and the tools named here are being
built. Sections marked *(draft)* will change. Read `docs/art/style-bible.md`, "Real and alive,
never clean" first: this document is how that section is carried out.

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

### Painted locomotive and coach (`loco_paint`, `coach_paint`)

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

### Goods wagon (`wagon`)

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

### Track and ballast (`rail`, `sleeper`, `ballast`)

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
through its own UV layer named **`wmask`** (an automatic non-overlapping unwrap, added as the
last UV layer: `TEXCOORD_1` in the glb when the asset has one UV layer of its own). Linear data,
not sRGB, 512 or 1024 px, about 40 to 90 px per metre. It holds only what the engine cannot
compute for itself:

| Channel | Name | 0 | 1 | What it is, exactly |
|---|---|---|---|---|
| R | **grime** | open, exposed | deep crevice, contact | Where dirt collects and stays: tight cavities (ambient occlusion within 8 cm) plus larger sheltered recesses and contact with the ground (occlusion within 1.2 m, an implied ground plane included) |
| G | **edge** | flat face, inside corner | sharp exposed edge, thin raised part | Where paint and patina are rubbed off: convex edges within 2 cm and thin or proud parts within 10 cm (handrails, beading, rivets, steps), switched off inside cavities |
| B | **run-off** | no source above within 2.5 m | directly below a source | Where water runs: for each point, the distance **up the surface** to the first ledge, sill, band, fixing or joint that sticks out 3 cm or more. Stored as `1 - distance / 2.5 m`, so the engine knows both that there is a streak and how far down it the point is |
| A | **sky** | fully sheltered, never rained on | open to the sky | How much of the sky straight above (a cone about the vertical) the point can see within 3 m: under eaves, canopies, sills, running boards and inside arches it falls to 0 |

Notes:

- **Run-off is a distance, not a picture of a streak.** The streak itself comes from the overlay
  strip, sampled at `(horizontal position, distance below the source)`, so every streak starts
  exactly at its ledge and no two are alike. On sloped surfaces "up" means up the slope, so roofs
  get their runs below chimneys, dormers and flashings.
- **Sky** is what separates washed faces from sheltered ones (rule 2). It also gates moss, algae,
  fading and snow.
- The mask is baked with the asset standing at its origin, upright. Assets are never tilted in
  the game by more than a few degrees, so "down" in the mask stays down.
- Moving parts get their own mask; anything that spins (wheels, rods) uses R and G only.
- The mask never replaces the ambient occlusion in the asset's own ORM texture or vertex colour.

## The overlay library

Tileable overlays from GPT image (`art/2d/weather/<name>/overlay.png`), each
**the dirt alone on a featureless card**, turned into masks on the build PC by
`art/blender/weather/overlays.py` into `C:\ttd\weather\overlays\` (index: `index.json`, copied
to `art/2d/weather/index.json`). All masks are linear, **1 = the effect is present**.

| Overlay | Covers | Tiles | What |
|---|---|---|---|
| `grunge_blotch` | 4 m | both ways | Soft blotchy grime and fading, the large-scale unevenness of everything |
| `dust_speckle` | 1 m | both ways | Fine dust film, specks and spatter: the close-range breakup |
| `streaks_rain` | 2 m wide, 2 m tall | sideways only | Many thin rain streaks hanging from the top edge |
| `streaks_leak` | 2 m wide, 2 m tall | sideways only | A few strong leak runs from points on the top edge |
| `soot` | 2 m | both ways | Billowing soot and smoke deposit |
| `moss_lichen` | 1 m | both ways | Moss cushions and lichen rosettes, **in colour**, with a coverage mask |
| `algae_damp` | 2 m | both ways | Mottled damp and algae staining |
| `rust` | 1 m | both ways | Rust blooms and pitting, **in colour**, with a coverage mask |
| `paint_chips` | 1 m | both ways | Chipped and flaked paint, a hard-edged mask |
| `mud_splash` | 2 m wide, 2 m tall | sideways only | Mud and spatter standing on the bottom edge, gone by 1 m up |
| `water_stain` | 2 m | both ways | Dried water stains with tide-mark edges |
| `oil_grease` | 1 m | both ways | Oil blots, drips and smears |
| `cracks` | 2 m | both ways | Fine crack network |
| `bird_droppings` | 1 m | both ways | White splats with short runs |
| `puddle` | 4 m | both ways | Puddle shapes with a wet halo (ground only) |

For the engine they are packed by the size they cover, so one sample serves several effects
(see "Engine specification").

## The recipe *(draft: the numbers are being tuned against renders)*

`saturate(x)` clamps to 0..1; `lerp(a, b, t)`; `ss(a, b, x)` is smoothstep. Colours are linear RGB.

**Inputs per pixel**

| Symbol | What |
|---|---|
| `C, r, m` | the asset's own base colour, roughness, metallic |
| `P` | weathering position in metres: the asset's local position plus a per-instance offset (so the pattern rides with a moving vehicle and differs per instance) |
| `N` | world normal; `up = saturate(N.z)`, `side = 1 - abs(N.z)` |
| `h` | height in metres above the asset's own ground (rail top for rolling stock) |
| `north` | `saturate(dot(N, north))`, how much the face looks away from the sun |
| `M` | the mask: `M.r` grime, `M.g` edge, `M.b` run-off, `M.a` sky |
| `age, damp, soot` | the instance's numbers, 0..1 |
| `k.*` | the class's numbers (table in "Parameters") |

**Overlays** are sampled on the plane the surface faces most (`P.yz`, `P.xz` or `P.xy` by the
largest component of the local normal), at the real size they cover:
`Gr = grunge(P / 4)`, `Gr2 = grunge(P / 11 + 0.37)`, `Du = dust(P / 1)`, `So`, `Al`, `Ws`, `Cr`
at 2 m, `Ch`, `Oi`, `Ru`, `Mo`, `Bd` at 1 m. Streak strips use
`u = horizontal position along the face`, and for `v`:

```
d      = (1 - M.b) * 2.5                       distance below the source, metres
St, Lk = streaks_rain(u / 2, d / 2), streaks_leak(u / 2, d / 2)
Mu     = mud_splash(u / 2, 1 - h / 2)          stands on the ground
```

**Age curves.** Each effect has its own onset: `e(a0, a1) = ss(a0, a1, age)`.

**The layers, in order**

```
1  tone      C *= 1 + k.var * (Gr2 - 0.5) * 2                              no two walls alike
   fade      f = k.fade * e(0.1, 0.9) * (0.35 + 0.65 * M.a) * (0.5 + Gr)
             C = lerp(C, luma(C) * k.fade_tint, f)                          sun and rain chalk the exposed faces

2  wash      g = saturate(M.r * (0.6 + 0.8 * Gr) * k.wash * e(0.0, 0.5))
             C = lerp(C, C * k.wash_tint, g)                                dark, in the recesses
   film      d0 = saturate(k.film * e(0.05, 0.7) * (0.3 + Gr) * (1.25 - M.a * side) * (0.6 + 0.8 * Du))
             C = lerp(C, k.dust_col, d0 * 0.6)                              opaque dust where rain does not wash

3  streaks   s0 = (M.b > 0) * ss(0, 0.25, M.b) * side * e(0.05, 0.6)
             st = saturate(s0 * (k.streak * St + k.leak * Lk * ss(0.45, 0.6, Gr2)))
             C = lerp(C, k.streak_col, st)

4  wear      t = k.wear * e(0.15, 1.0)
             w = ss(1 - t, 1 - t + 0.1, 0.6 * M.g + 0.5 * Ch + 0.15 * (Du - 0.5))
             C, r, m = lerp((C, r, m), k.under, w)                          the layer below shows
   rust      ru = saturate(w * k.rust * e(0.3, 0.9) + Ru.a * k.bloom * e(0.4, 1.0) * (0.4 + M.r))
             C = lerp(C, Ru.rgb, ru);  m = lerp(m, 0, ru)

5  damp foot a0 = saturate(1 - h / k.damp_h) ^ 1.5
             al = saturate(Al * 1.6 * a0 * k.algae * e(0.15, 0.8) * (0.5 + 0.5 * north) * (0.5 + damp))
             C = lerp(C, C * (0.45, 0.52, 0.36), al)
   moss      mo = ss(0.45, 0.7, Mo.a * (up * up + 0.6 * M.r) * (0.4 + 0.6 * north) * M.a
                               * k.moss * e(0.3, 1.0) * (0.6 + 0.8 * damp) * 2)
             C = lerp(C, Mo.rgb, mo)

6  soot      so = saturate((soot * sootField + k.soot_self) * (So * (0.4 + up) + 0.5 * M.r) * e(0.0, 0.6))
             C = lerp(C, (0.022, 0.021, 0.020), 0.9 * so)
   low dust  dl = saturate((1 - h / k.dust_h) ^ 2 * (0.4 + Du) * (0.5 + Gr) * k.dust * e(0.0, 0.5))
             C = lerp(C, k.dust_col, dl)
   splash    sp = Mu * k.splash * e(0.0, 0.4);  C = lerp(C, k.earth_col, sp)
   droppings bd = Bd * up^3 * M.g * k.bird * e(0.3, 1.0);  C = lerp(C, (0.8, 0.8, 0.76), bd)

7  wet       wt = damp * k.porous * saturate(0.6 * a0 + 0.4 * M.r + st)
             C *= lerp(1, 0.7, wt)

8  roughness r = lerp(r, 0.9, saturate(d0 + dl + st + so + mo + sp))        deposits are matt
             r = lerp(r, k.under_rough, w);  r = lerp(r, r * 0.5, wt)       wear and wet are not
             r = saturate(r + k.rvar * (Gr - 0.5))                          even clean paint has uneven gloss
```

`sootField` is 1 near the asset's smoke sources (the `smoke` and `chimney_*` anchors of the
sidecar) and falls off with distance; it also runs down the mask's run-off below them.

## Parameters *(draft)*

**Per instance** (set by the game): `age` 0..1 (default 0.5), `damp` 0..1 (default 0.3; the season
and weather raise it), `soot` 0..1 (default 0.5; vehicles: rises with distance run, falls when
cleaned), `seed`.

**Per class**: the `k.*` numbers and colours live in `art/blender/weather/recipe.json`, the one
source both the Blender preview and the Unreal material read. The class of a material slot is
chosen by the first matching rule of that file's `slots` table (for example `m_paint_green` on a
`rolling` asset → `loco_paint`, `m_brick*` → `brick`, `m_roof_clay` → `roof_clay`).

## How to use it today *(draft: the tools are being built; names may change)*

```python
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))   # art/blender
from weather import masks, preview

info = masks.bake(ob, "house_cottage_a")          # adds the UV layer "wmask", writes house_cottage_a_wmask.png
preview.apply(ob, age=0.5, damp=0.3, soot=0.5, seed=7, category="building", anchors=side["anchors"])
wb.gamecam(ob, wb.out("house_cottage_a_weathered_near.jpg"), shot="near")
```

## The ground *(to be written with the scene test)*

## Engine specification *(to be written)*

## What the generic layer cannot do *(to be written)*
