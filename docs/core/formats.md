# File formats

All text formats share one syntax (`wb/text.h`): one statement per line, words separated by
blanks, `"double quotes"` round text with spaces, `#` starts a comment.

## Object registry: `content/objects.wbreg`

```
object <id> <category> [footprint <w> <h>] [height <m>] [radius <dm>] [edge | edge_y] [water] [asset <id>]
```

Explained at the top of the file itself. Category is `building`, `nature`, `prop`, `life` or
`structure`. The order of the lines is the type index the simulation uses; snapshots store the
ids, so reordering the file does not break a save.

## Vehicle roster: `content/vehicles.wbveh`

Blocks of `vehicle <id>` ... `end`, with `name`, `asset`, `role`, `length`, `mass`, `power`,
`tractive`, `max_speed`, `brake`, `guide <front> <rear>`, `bogie <pivot> <radius> <axle
offsets...>`, `axle <position> <radius> [driver]`. Units and meaning are at the top of the file.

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
track x y pieces                # pieces: ns ew ne se sw nw joined with +
bridge x0 y0 x1 y1 level ns|ew
tunnel x0 y0 x1 y1 level ns|ew
station "Name"                  # stations are numbered from 1 in the order they appear
platform <station> x y ns|ew length none|a|b|ab
line "Name" <speed limit mm/s>  # lines are numbered from 1
stop <line> <station> <track, 0 = any> <dwell ticks>
train <line or 0> x y surface|bridge|tunnel <piece> fwd|rev <head offset mm> <vehicle ids, front first>
object <id> <x mm> <y mm> <rotation> <variant>   # rotation: quarter turns 0..3, or q+f (see below)
backdrop <cell mm> <origin x mm> <origin y mm> <width> <height>
r 52 55 61 ...                  # heights in decimetres, north row first
backdropcover
r gggcccfff...                  # ground codes (w = water)
end
```

An object's rotation is a number of quarter turns counter-clockwise (0 = the front faces
south; for a hedge, fence or wall, 0 = it runs east-west). An object without a footprint may
turn freely: `q+f` means `q` quarter turns plus `f` sixty-fourths of a quarter turn (1..63), so
`1+32` is 135 degrees. Hedges, fences and walls may stand anywhere, not only on tile edges.
In a snapshot both share the one rotation byte (`q | f << 2`).

Under water the `ground` grid shows `s`; the `water` lines make the tiles water. A map holds a
starting state: trains are written where they stand, not what they were doing.

## Replay: `*.wbreplay`

```
wbreplay 1
world new <width> <height> <base level> <seed>      # or:  world map <file.wbmap>
cmd <tick> <company> <command name> a0 a1 a2 a3 a4 a5 ["text"]
check <tick> <16 hex digits>                         # the state hash after that many ticks
end <tick> <16 hex digits>
```

Commands apply at the start of the tick they name, in file order. Command names are those of
`wb::cmd_name` (`build_track`, `terraform`, ...); arguments are in `wb/command.h`.

## Snapshot (binary)

`World::save_snapshot` / `Sim::save_state`. Little-endian, no padding:

```
u32  magic "WBSV"
u32  version (1)
u32  n, then n strings: object ids in content order       (lets a newer build remap indices)
u32  n, then n strings: vehicle ids
     the state stream: content hash, seed, tick, random generator, calendar, map (name, size,
     corners, tiles, objects, backdrop), stations, lines, trains, companies, pending commands
```

The state stream is exactly what the state hash is computed over (`World::save`). A snapshot of
another version is refused; a damaged one is refused without crashing.
