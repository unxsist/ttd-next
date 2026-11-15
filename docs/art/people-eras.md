# People of every era: the wardrobe plan

Owner: `art-people` (quality pass, 15 November 2026). Every person in the game wore 1905 clothes in every year. This is
how that ends.

## How it works

- **Same people, new clothes.** The map still places era-neutral ids (`person_man_a`, `person_woman_b`,
  `person_traveller_a`, `person_child_a`...). The game dresses each one for its year from the era sets:
  `person_<year>_<pool>_<letter>` (`art/blender/life/wardrobe.py`; engine: `game/Source/Waybill/Private/WbLifeWardrobe.cpp`).
- **Pools**: `man`, `woman` (from `person_man_*`, `person_woman_*`), `girl`, `boy` (`child_a`, `child_b`), `traveller_m`,
  `traveller_f`, `seated_m`, `seated_f`; later `porter`, `guard`, `stationmaster`, `labourer`, `farmhand`, `angler`.
  Letter `d` in `man`/`woman` is an old person, dressed one era behind.
- **Which era.** A set covers the years nearer to it than to its neighbours (1905 set to 1917, 1930 set 1918 to 1942,
  1955 set 1943 to 1963, 1972 set 1964 to 1981, 1992 set 1982 to 2003, 2015 set 2004 to 2029, 2045 set from 2030).
  Early in an era up to 38% of adults still wear the last era's clothes, falling to 8% (the old, the slow); children
  never. The choice is the person's own seed, so nobody flickers between years.
- **When the era turns during a game**, people change out of sight (indoors, aboard, more than 350 m from the camera).
- **Old trades end.** The smith, the mower and the carter are not cast once their era is 35 years gone.
- No era set imported: everything is drawn as before (the 1905 cast).

## The eras (silhouette first, then colour)

From the game camera a person is 10 to 40 pixels tall: hats or no hats, hem length, coat length, trousers on women and
the colour of the top half carry the decade. Colours follow `docs/art/colour.md` section 4; about one person in four
wears a clear colour even in the dark eras.

| Set | Years | Silhouette | Colour |
|---|---|---|---|
| 1870 | 1850–1887 | top hats, frock coats, beards, crinolines then bustles, bonnets and shawls, the labourer's smock | black, brown, navy; madder, mustard and blue shawls, plum and green dresses |
| 1905 (the existing cast) | 1888–1917 | bowlers, toppers, boaters, wide flowered hats; floor-length skirts, frock coats | black, brown, navy, white, claret; madder and mustard shawls |
| 1930 | 1918–1942 | trilbies, cloche hats, long overcoats, calf-length coats and dresses (legs show), wide trousers, gymslips and shorts | camel, bottle green, burgundy, cornflower, charcoal |
| 1955 | 1943–1963 | hats going (some trilbies), headscarves, raincoats, full calf skirts, pencil skirts, leather jacket and jeans | grey, brown, beige macs; cherry, pastel pink, powder blue, mint, teal |
| 1972 | 1964–1981 | long hair, beards and moustaches, flares, minis and maxis, parkas with hoods, polo necks, denim | mustard, orange, rust, brown, denim, cherry, teal |
| 1992 | 1982–2003 | perms, baseball caps, shell suits, cagoules, shoulder pads, leggings, white trainers, backpacks | purple, teal, fuchsia, royal blue, red, denim, yellow |
| 2015 | 2004–2029 | puffer jackets, hoodies, skinny jeans, beanies, headphones, phones in hand, takeaway coffee, a headscarf | black, grey, camel, olive; pink and red on children; a mixed town |
| 2045 (The Quiet) | 2030 on | long light coats, loose wide trousers, work jackets, sling and cloth bags, no hats | white, sand, sage, grey, navy; accents rust, mustard, cobalt |

**Most of each era is dressed plainly for its year**; the signature pieces (flares, shell suits, a quiff, shoulder pads)
are on two or three figures of a set, never the whole street (plan, 15 November).

Per era: 3 men, 3 women, an old man and an old woman, a girl, a boy, two travellers with luggage, a man and a woman
seated: 14 figures, each with the clips of its pool (idle, walk, talk; run for children; step_up for travellers; sit).
New idle gesture `phone` (the phone comes up and is read, head bowed) for 2005 on.

References: `art/2d/pass5/people/era_<year>/lineup.png` (GPT image, for silhouette and colour only).

## State (15 November)

All 122 figures built and exported (`C:\ttd\export\life`): 1870, 1930, 1955, 1972, 1992, 2015 and 2045 sets of 14 plus a
pram parent each from 1930 (cast for about 6% of adults), railway staff and workers for 1955, 1992 and 2045. Reviewed
on the review stage at 150 m and close (the working notes, `1804_*`); colour's verdicts applied.
LODs: every figure has LOD1 and LOD2 in game (2,890 / 520 / 150 triangles, screen sizes 1.0 / 0.04 / 0.012);
the import commandlet cannot attach them, so after an import of people run `tools/integration/imports/people_lods.sh`
(`game/Tools/Integration/people_lods.py`, a full editor session). Keep exporting `_lod1`/`_lod2` as now. All 122 are in main and in v0.5b. The 1905 cast was
rebuilt to the same standard (`cast1905.py`, same ids) for v0.5c. Not yet done: looking at them in the game
itself at 3440 x 1440 (the slots were full and the player was playing); per-person colour (paint-code groups 18 to 21).

## Still to come (in this order)

1. Built, first pass: railway staff and workers in 1955, 1992 and 2045 clothes (guard, porter, stationmaster, labourer,
   farm hand, angler; hi-vis orange from 1992, yellow in 2045, hard hats on site). The 1905 cast covers them before 1930.
2. Per-instance colour through the town's paint codes (`docs/art/town-colour.md` section 3): groups 18 coat, 19 hat,
   20 lower, 21 bag in step-1 encoding, not repainted with the year; waits on the integrator's alpha-byte test.
3. Built, first pass: the 1870 set.
4. Prams and pushchairs (1930 on, `push`), wheeled suitcases (1990 on), bicycles with riders (with the road traffic).
