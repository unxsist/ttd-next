# File formats

All text formats share one syntax (`wb/text.h`): one statement per line, words separated by
blanks, `"double quotes"` round text with spaces, `#` starts a comment.

## Object registry: `content/objects.wbreg`

```
object <id> <category> [footprint <w> <h>] [height <m>] [radius <dm>] [edge | edge_y] [water] [asset <id>]
       [population <n>] [accept <passenger points> <mail points>] [accepts <cargo> <points>]
       [class <1..6>] [plot housing|centre|industry|station_quarter] [years <first> <last>] [keep]
       [main_road] [per <people>]
```

`class`, `plot`, `years`, `keep`, `main_road` and `per` say what towns build through the decades
(docs/core/api.md 17.5).

Explained at the top of the file itself. Category is `building`, `nature`, `prop`, `life` or
`structure`. The order of the lines is the type index the simulation uses; snapshots store the
ids, so reordering the file does not break a save.

## Vehicle roster: `content/vehicles.wbveh`

Blocks of `vehicle <id>` ... `end`, with `name`, `asset`, `role`, `length`, `mass`, `power`,
`tractive`, `max_speed`, `brake`, `guide <front> <rear>`, `bogie <pivot> <radius> <axle
offsets...>`, `axle <position> <radius> [driver]`. Units and meaning are at the top of the file.

The roster also says what a vehicle costs and carries: `price`, `running_cost` (per economy
year), `capacity <cargo id> <units>`, `cab none|front|both` (which way it can lead a train) and
`stays_with_engine` (a tender). Through time: `years`, `life`, `reliability`, `traction`, `needs`,
and `fare <per mille>` (what its passengers pay against an ordinary coach; default 1000).

## Cargo: `content/cargo.wbdata`

```
cargo <id> "Name" <unit word> rate <milli per unit-km> base <m> fast <ticks> slow <ticks> floor <per mille> mass <kg> handling <units per second and vehicle> patience <ticks>
```

One line per cargo (see the top of the file). **Read before the roster**, which names cargo
ids. `passengers` and `mail` are the two the simulation knows by name.

## Bridge kinds: `content/bridges.wbdata`

```
bridge <id> "Name" tile <price> level <price per metre of pier> max_height <m> top_speed <mm/s, 0 = none> abutment <mm>
```

The id is the prefix of the kind's art kit. `abutment` is how far the abutment reaches into
the bank (the kit's `into_bank_m`): track must run straight on from the bridge that far.

## Industry types: `content/industries.wbdata`

```
industry <id> "Name" primary|processing|consumer footprint <w> <h> [produce <cargo> <units/month>]
         [input <cargo> <units/run>] [output <cargo> <units/run>] [capacity <runs/month>] [accept <cargo>] [asset <id>]
```

Read after the cargo, before the objects. Objects may name one more cargo they take in:
`accepts <cargo id> <points>`.

`wb::load_content` reads all five files in the right order; the list is in `content.cpp`
(`kContentFiles`) and nowhere else.

## Map: `*.wbmap`

A readable description of a starting world. Loading applies it through the same commands and
checks the game uses, so a map cannot describe something the rules forbid; an error names the
line. Saving a loaded map gives the same text back.

```
wbmap 1
name "Hollowbrook"
seed 19050512
size 64 64                      # tiles
calendar 1905 131 36000         # year, day of the year (0-based), ticks per year [frozen]
company 0 "Name" 0 unlimited    # index, name, money, unlimited | limited

heights                         # (height + 1) rows of (width + 1) corner levels, NORTH ROW FIRST
r 12 12 13 ...
ground                          # height rows of width one-letter codes, north row first
r ggggmmmccc...                 #   g grass  m meadow  p pasture  c cereal  y rapeseed  r roots
                                #   u ploughed  f forest floor  k rock  s sand  C cobbled road
                                #   l dirt lane  P paving  v gravel  d garden
groundvar                       # optional: two hex digits per tile (Tile::ground_var)
r 00a1...
water x0 y0 x1 y1 level         # a rectangle of tiles becomes water with that surface level
forest x0 y0 x1 y1 tree-id density
rules station_blocks            # optional: with no signals, station to station is one block (new games)
track x y pieces                # pieces: ns ew ne se sw nw joined with +
track x y pieces flat 7         # ... on a formation of its own (a bank or a cutting): flat | rise_n |
                                #     rise_e | rise_s | rise_w | tilt_ne | tilt_se | tilt_sw | tilt_nw,
                                #     then its level (the low edge's; a diagonal's may end in .5)
depot x y s|e|n|w level "Name" [maglev]   # a depot tile; its track leaves by that side (maglev: a guideway's)
rail x y <surface> <deck> <bore>                # track kinds where not plain: 1 wired, 2 high-speed, 3 maglev guideway
signal x y surface|bridge|tunnel|guide <piece> fwd|rev|both   # fwd faces trains running south to north or west to east
curve surface|guide hx hy heading left|right radius_mm   # a big curve (api.md 8.1): its corner node, the heading in; before the guideway
bridge x0 y0 x1 y1 level ns|ew [bridge kind id]
tunnel x0 y0 x1 y1 level ns|ew
station "Name"                  # stations are numbered from 1 in the order they appear
platform <station> x y ns|ew length none|a|b|ab [guide <level>]   # guide: up on an elevated guideway
guide x y pieces formation level [pylon]         # an elevated guideway (api.md 17.8), after the stations;
                                                 #   level: its running surface; consecutive lines are one command
stationref <station> x y        # optional: the tile payment distances are measured from
line "Name" <speed limit mm/s>  # lines are numbered from 1
stop <line> <station> <track, 0 = any> <dwell ticks, 0 = until loading is done>
consist <line> <vehicle ids, front first>        # what the line's trains are built to
train <line or 0> x y surface|bridge|tunnel|guide <piece> fwd|rev <head offset mm> <vehicle ids, front first>
road x y <class> <edges> <surface>              # one road per tile; before the towns (docs/core/api.md 17.4)
town "Name" <centre x> <centre y>                # before the objects: a house joins the nearest town
plan road <town#> x y <class> <edges> <opens at population>   # the town's plan, after the towns
plan block <town#> x0 y0 x1 y1 housing|centre|industry|station_quarter|park
plan reserve <town#> x0 y0 x1 y1 ring_road|growth|station_quarter
industry <type id> x y                           # its footprint's south-west tile; after the towns
object <id> <x mm> <y mm> <rotation> <variant> [<built> [<town#>]]   # rotation: quarter turns 0..3, or q+f (see below)
backdrop <cell mm> <origin x mm> <origin y mm> <width> <height>
r 52 55 61 ...                  # heights in decimetres, north row first
backdropcover
r gggcccfff...                  # ground codes (w = water)
end
```

A town's building may carry the year it was built and, when its town is not the nearest within
64 tiles (a town that has spread), that town's number (docs/core/api.md 17.6). Without a year, a
map's own buildings get a keyed year their type was built in.

An object's rotation is a number of quarter turns counter-clockwise (0 = the front faces
south; for a hedge, fence or wall, 0 = it runs east-west). An object without a footprint may
turn freely: `q+f` means `q` quarter turns plus `f` sixty-fourths of a quarter turn (1..63), so
`1+32` is 135 degrees. Hedges, fences and walls may stand anywhere, not only on tile edges.
In a snapshot both share the one rotation byte (`q | f << 2`).

Under water the `ground` grid shows `s`; the `water` lines make the tiles water. A map holds a
starting state: trains are written where they stand, not what they were doing; trains in
depots, waiting passengers, ratings and the books are not in it (a saved game is a snapshot).
What a map contains was not paid for: loading builds it free of charge, and a `limited`
company starts with exactly the money its line says.

## Replay: `*.wbreplay`

```
wbreplay 1
world new <width> <height> <base level> <seed>      # or:  world map <file.wbmap>
cmd <tick> <company> <command name> a0 a1 a2 a3 a4 a5 ["text"] [ext n n n ...]
check <tick> <16 hex digits>                         # the state hash after that many ticks
end <tick> <16 hex digits>
```

Commands apply at the start of the tick they name, in file order. Command names are those of
`wb::cmd_name` (`build_track`, `terraform`, ...); arguments are in `wb/command.h`. Commands
that carry a list (`lay_track`, `lift_track`: four numbers per piece; `set_signals`: three;
`line_set_consist`: the vehicle type indices) write it after `ext`.

## Snapshot (binary)

`World::save_snapshot` / `Sim::save_state`. Little-endian, no padding:

```
u32  magic "WBSV"
u32  version (6)
u32  n, then n strings: object ids in content order       (lets a newer build remap indices)
u32  n, then n strings: vehicle ids
u32  n, then n strings: cargo ids                          (must be the same list on loading)
u32  n, then n strings: bridge kind ids                    (the same)
     the state stream: content hash, seed, tick, random generator, calendar, map (name, size,
     corners, tiles with their formations and guideways, objects, big curves, backdrop), stations with their cargo,
     lines, trains with what they carry, towns and their houses, depots, the block rule,
     companies with their books, pending commands
```

The state stream is exactly what the state hash is computed over (`World::save`). A snapshot of
another version is refused; a damaged one is refused without crashing.
