# The new modes on screen (night 3, engine C)

What draws the player's road vehicles, ships, aircraft, the stations made of parts, the waterworks and the new
cargoes, where it lives, and how to look at it. Code: `game/Source/Waybill/Public/WbModes.h`, `Private/WbModes.cpp`;
small hooks in `WbRailWorld` (owns `FWbModes`), `WbTraffic` (the fleet), `WbObjects` (rockers, slewing cranes),
`WbSteam` (moving and damped chimneys), `WaybillCore/WbRailSim` (exported wrappers round the core's pose functions:
the core is compiled into WaybillCore and exports nothing itself). Materials: `game/Tools/Editor/modes_materials.py`
(`/Game/Generated/Materials/Modes`: wake foam, contrails, lamps) and the water in `wb_ground.py` (`M_Water`).

## What reads the core

Everything reads the Snapshot's views and switches on by itself when the field exists (`requires` checks), so the
game builds on any core:

| Mode | Core | On screen |
|---|---|---|
| Road (core 1, api.md 20) | `Snapshot::road_vehicles`, `pose_road_vehicle`, `road_place` | the player's buses and lorries drawn by the traffic (`FWbTraffic::SetFleet`) in the company colour (tune `modes.livery`, default a deep teal no town vehicle wears), moved onto the exact lane the ambient cars use; brake lights while slowing or standing, near-side indicators at the stop, off-side pulling away; a lorry's load part (sacks, sheeted load) only when it carries something; on a bridge deck the core's height |
| Station parts | `StationView::parts`, `DepotView::mode` | bus stops, lorry kerbs, bus bays, lorry bays by era (art 13: `stop_bus_*`, `stop_lorry_kerb_*`, `stop_bus_bay_*`, `stop_lorry_*`), road depots `depot_road_*`; a lorry bay's waiting freight as short loads across its dock |
| Water (core 4, api.md 22) | `Snapshot::ships`, `::locks`, `pose_ship`, `pose_lock`, `water_work` | hulls on the water (pitch, roll, squat; paddle wheels and rotor sails turn), funnel smoke through the steam, navigation lights, foam (wash, the wedge's arms, the bow wave) and the Kelvin waves in the water itself; canal pieces by their ways and towpath side; locks by rise with the gate leaves swinging and the chamber's water at its level; quays by era with dock cranes and scattered barrels and crates; shipyards; the sea (swell, chop, whitecaps, breakers and swash) where the water lies at the sea level |
| Air (core 5, api.md 21) | `Snapshot::aircraft`, `::airports`, `pose_aircraft`, `airport_draw` | aircraft with their pose (the core's pitch, bank and compressed altitude), propellers on their shafts with the blur disc, gear folding over eight seconds, taildraggers level in flight, navigation and landing lights, flashing beacons, contrails above `modes.contrail_above_m`; airport pieces and buildings with their parts, edge and approach lamps; at a stand: steps, fuel bowser, tug and carts |
| Industries (core 3) | `IndustryStatus` | stock piles at the industry art's `pile_<cargo>_*` anchors (art 13's short loads), growing and shrinking with what is unfetched or waiting; refinery flare, firing and molten-metal glow, `smoke_*` stacks; pumpjacks rock, cranes slew; failing: `_struggling` / `_closed` overlays (core 3's `look`), smoke damped, cold and empty when closed |

## How to look at it

Scenes (saves with the modes already at work):

- `tools/modes/scene_modes.cpp` (build: `g++ -std=c++20 -O1 -Icore/include core/src/wb_core_unity.cpp tools/modes/scene_modes.cpp -o build/scene_modes -lpthread`):
  `tools/modes/scenes/air_marlvale.txt` (two airports, turboprops), `road_marlvale.txt` (double-deckers between two towns).
- Core 1's `wb_road_scene`, core 4's `wb_water_scene --scene weir|coast`.
- Shot lists in `tools/modes/shots/`. A capture: copy the save to the build PC, then
  `tools/rail/run.sh <label> capture 30 --shots tools/modes/shots/coast.txt -wbnoui -load=C:/ttd/captures-modes/coast.wbsave`.
- `-modesdemo` sails made-up ships on the map's own water and flies a circuit (to judge the look on any map);
  `-modesfollow=ship1:200` keeps the player camera on one. `modes.sea_level = <m>` treats that water as sea.

Review frames: `docs/review/modes/`.
