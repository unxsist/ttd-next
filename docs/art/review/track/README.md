# Track: review (second pass, 2026-11-13)

The permanent way and the lineside furniture, rebuilt for the photoreal look. How the parts go together is in
[`track-system.md`](track-system.md); every id, dimension, origin and end row is as it was.

**Every image here is of the exported build**: the `.glb` files and their weathering masks were loaded back from
`C:\ttd\export` (track, one run; lineside furniture), laid out, and rendered on the library's
meadow photograph with the neutral colour look. "Weathered" frames have the weathering preview on
(`weather.preview`, the engine's shared layer as Blender shows it) at each sidecar's suggested age.

![Macro, weathered](track_export_02_macro_weathered.jpg)
![Near, weathered](track_export_04_near_weathered.jpg)

| Image | What |
|---|---|
| `track_export_01_macro_clean`, `_02_macro_weathered` | 12 m from the line: plain panels `a b a c ...`, the switch blades, a check rail |
| `track_export_03_near_clean`, `_04_near_weathered` | 30 m: the same run with the 26 degree crossing and a siding stub of `track_panel_siding_2m` leaving it |
| `track_export_06_far_weathered` | 150 m, the play distance |
| `prop_rail_set_01_clean`, `_02_weathered`, `_03_near_weathered` | the lineside furniture in one row |

The turnout in these frames is dressing laid on a straight run: blades, crossing and check rail are where the
renderer would put them, but there are no closure rails and the main rail runs through the crossing, so it does not
look like a finished turnout. That is the renderer's geometry, not these parts'.

## Verdict against the target (`docs/art/keyart_real_station.jpg`)

**The plain line: good, and for the first time it reads as a photograph of track rather than a model of it. Not yet
the target.**

- Right: the ballast is real crushed stone now (the library photograph with its own height map, loose stones along
  the shoulders and against the sleepers); every sleeper is a different real timber, with a dark replaced one and a
  bleached split one in the mix; rails, chairs and fishplates are a dark rust brown; keys are grey oak; chairs are dark
  with oil; the foot of the shoulder is dark with cinders; under the weathering layer the four-foot has its oil stripe
  and the ballast its rust beside the rails.
- **The running band is the miss.** It is there (about 5 cm of metallic steel on the gauge side of the head, on its own
  slot `nosnow_steel_track`), but in these renders it is a pale grey line, not the bright polished head of the target:
  from 150 m the rails read dark. Part of that is the review sky, which gives a metal nothing bright to reflect; I
  cannot tell from here how much. **Check it in the engine under the real sky before the hero shot**; if it is still
  dull there, the cure is in the material (lower roughness, a brighter steel), not in the mesh.
- No plants. The target has weeds and grass at the edge; the bed here ends in a hard line against the meadow. Scatter
  and the terrain's cess have to do that.
- The top of the bed between the sleepers is still a displaced 3 cm grid under the stones: convincing at 12 m, not at 3.
- The ballast is cleaner and greyer than the target's; that is the library photograph and the suggested age (0.45).

**`track_panel_siding_2m` (new): good.** Weedy ballast, silver split sleepers, a rusty head: it reads as a yard road
at once. Its grass is in the photograph only; it wants tufts between the sleepers.

**`track_frog_26` (new), `track_frog`, `track_point_blades`: usable, not good.** Correct angle now, same simplified
build as before; the blades are still straight (no planed curve: not done).

**Lineside furniture: good in form, weathered by the shared layer, with a little of its own.** Slots are named by
class now, so paint, bare timber, iron and brass weather differently; rungs are worn to the metal, the fence and the
telegraph pole are bleached and one fence post has started to go over, the signal's shoe rusts, the hut's chimney is
sooty at the top. The milepost is a cast post with two round-headed plates and quarter studs and reads as one.
Not done: lichen; paint worn from the lever's bar; buffer marks on the beam; any wear that needs its own texture.

## Not done in this pass

- Blades with a planed curve; more real stones as geometry between the sleepers beyond the loose ones; plants.
- Per-prop far and near frames (the set frames stand in for them), the family shot, the critique sheets.
- The trim sheet's iron, steel, paint and end-grain strips are still my first-day swatches; only ballast and sleeper
  timber are library photographs.
