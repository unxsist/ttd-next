# Rolling stock: the quality pass (2026-11-15)

This page is what the trains artist did about it, with honest verdicts.

Every frame here is the lineup (`art/blender/rolling/dev/lineup.py`): each train from its **exported** files on the near
track, the praised 1905 Kestrel on the next track at the same distance, the same photographic ground, a low afternoon
sun, and the game's lens (15 degrees horizontal, about a 137 mm lens) at 90 m ("game") and 40 m ("close"). The game
itself is the last word; the in-engine captures follow when the import is published.

## Where it started

![The ranked sheet, worst first](../../../progress/frames/trains_lineup_ranked_before.jpg)

Worst first: the 1960s box locomotives (Raven and Heron the same body), the 2000s box family (Shrike, Curlew, Rook),
the 1970 coach and its unit, the regional units, the 1970s wagons; the 1905 set closest to the Kestrel but colourless.
Common to all: no lettering anywhere, roofs that read white from above, coal modelled into the wagon.

## What changed

**Colour and lettering on what exists.** `livery.py` traces 2d's GPT-image marks (crests, wordmarks, private owners'
lettering, running numbers composed glyph by glyph) into thin painted geometry on the vehicles' skins, each side built
the right way round. Private-owner coal wagons in four owners' liveries as **body variants** (the engine picks one per
wagon); container flats with four shipping lines; the H&MR crest on the 1880 coaches, the Vale & Northern crest on the
1935 coach, the Union Railways mark and numbers on the Raven, Heron and 1970 coach; Ferroline, Vale Connect,
Larkspur and Halcyon on the modern stock; the Hobby in deep blue with dark red wheels and its nameplate; the Raven in
two-tone green; Vale Connect teal and purple; roofs per `docs/art/colour.md`.

![Goods trains before and after](../../../progress/frames/trains_goods_before_after.jpg)

![Liveries before and after](../../../progress/frames/trains_liveries_before_after.jpg)

**Variety: a steam kit.** `steam_kit.py` builds every new steam engine and tender from one spec (wheel arrangement,
inside or outside cylinders, boiler and firebox kind, chimney, dome and valves, platform, cab, livery), from the pieces
of the Kestrel's and the tank engine's builders. Lapwing 2-2-2 (1850), Dunlin 0-4-2 (1852), Plover 2-4-0 (1865),
Dotterel 0-6-0 (1878), Osprey 4-6-0 (1906), Bittern 2-8-0 (1911), Goshawk 4-6-0 (1922), Redstart 2-6-0 (1946),
Fieldfare 2-10-0 (1954), each with its tender. Its two other kinds put diesel bodies on the same frames: the Moorhen
shunter (bonnet and cab on coupled wheels and rods) and hood units on bogies (the Jackdaw Bo-Bo with one cab, the Buzzard
Co-Co with two).

**Variety: specs of the existing builders.** The 1850s four-wheel carriages and the Edwardian teak saloon (the
compartment coach's bay kit), the intercity coach, the bogie mail van and the Starling 1932 electric unit (the steel
coach builder), the Grebe and Sanderling diesel units (the regional unit builder), the Harrier diesel power cars (the
high-speed builder), the Dipper streamlined railcar (`railcar.py`, new), the steel mineral wagon.

**Engine side** (vehicles-engine): loads as cargo parts shown when loaded, body variants, lamps by direction at every
cab end, pantographs up on the trailing car.

## Verdicts

Honest scale: **premium** (stands beside the Kestrel) / **good** (a real thing, nothing wrong, not yet something you stop
for) / **not yet**.

| Piece | Verdict | Why |
|---|---|---|
| Private-owner coal wagons | **good, close to premium** | Real colour and lettering at the game camera; the coal comes and goes |
| Lapwing, Dunlin, Dotterel, Plover | **good** | Each reads as itself by wheels, splashers, cab and chimney; fewer fittings than the Kestrel (no cab detail, simpler pipework) |
| Osprey, Bittern, Goshawk, Redstart, Fieldfare | **good** | Right big shapes; outside motion; the high-platform engines are plainer than the Kestrel along the boiler |
| Hobby | **good** | The blue lifts it; the casing is still plain |
| 1880 coaches, saloon, four-wheel carriages | **good, close to premium** | The bay kit's panelling and crests |
| Raven, Heron | **not yet** | Re-liveried, not rebuilt: the box body and flat cab fronts are unchanged |
| Shrike, Curlew, Rook | **not yet** | Marks and colour only |
| 1970 coach, Kittiwake | **not yet, better** | Gangways, frames and marks; the body is still a plain tube |
| Linnet, Avocet, Peregrine, Tern | **good** from far | Colour and marks; surfaces plain close up |
| Starling, Grebe, Sanderling, Dipper, Harrier, Moorhen, Jackdaw, Buzzard | to judge in the game | New today |

## Evening round, exported for the second build

Structure: the Raven with noses, the Heron with a raked front, the Curlew's upright face, windows set back into every
modern body; the 1970 coach's roof dipping into rounded ends with welded seams, shell vents and filler hatches (the most
seen roof in the game was one blank slab), the same roof life on the Kittiwake. Signatures: the operator's slash behind
the Shrike's and Curlew's cabs; the Rook in white with a broad teal band and a dark visor (The Quiet); the Buzzard in rail
blue with yellow ends. The three big engines told apart: Bittern brass and copper, lined; Redstart in the Union's lined
dark green; Fieldfare plain black with smoke deflectors and a high-sided tender. Brass numberplates and painted numbers on
the steam kit's engines. Breadth: two more coal-wagon owners (Hollowbrook Co-op, Kemble) and the early tank wagon in three
liveries (Petrolea, Gas Light tar, Vale Dairies milk), all as body variants.

## Not good enough yet (for the overnight run)

Worst first. Nothing here was judged in the game yet; the evening exports were shipped without review renders.

1. **Shrike, Curlew, Rook**: still boxes with marks. Cab side windows are flat black; the bogies under the skirts read as an
   empty dark gap; the Rook's shape is a refrigerator however it is painted. Needs real cab-end sculpting (a nose, a visor,
   a chin), visible bogie frames, roof equipment that reads from above.
2. **Raven, Heron**: the new noses and raked front are unreviewed; check from the game camera before anything else.
3. **1970 coach and Kittiwake**: the new roof is unreviewed. Sides still a plain tube between the window band and skirt
   (no door droplights, no bodyside handles that read).
4. **Steam wheels** read pale grey-green or silver at the game camera on the Dotterel and Plover (brake-dust weathering
   too strong for black or green wheels?); for `colour` to check against the recipe.
5. **Steam kit engines** are plainer than the Kestrel along the boiler and in the cab (no cab interior, fewer pipes).
6. **Buzzard**: flat cab ends, square windows without gaskets; the bonnet top is one plain slab.
7. **Mail van**: one plain red box; needs the van doors' hardware and roof vents.
8. Not started: Wagtail, modern wagons (2005 on), a Kestrel-level cab in the steam kit.
9. Modern roofs read near white from above: waiting for `colour`'s verdict.
