# The fleet: what a player can choose between, in every era and mode

Owner: `fleet` (quality pass, 2026-11-15). In the transport games the player loves, every era offers
several models per mode, each with its own look and character; new ones keep arriving while old ones
are withdrawn, so the fleet is always a choice and always changing.

This document is the roster's design: the count of what exists (section 1), the gaps (2), the roster
we want (3), the order in which the artists build it (4), the borrows still to pay back (5), the
balance rules and checks (6), and what the buy windows need (7). The data is
`content/vehicles.wbveh` (road rows from `tools/content/road_roster.py`).

All names are our own: invented classes, makers and places with the flavour of real history. Never a
real maker's or operator's name, and nothing from Transport Tycoon or OpenTTD (their lists, names and
numbers are off limits: hard rule 1). Real history only tells us what existed when.

## 0. Status (2026-11-15)

On main (6b9e6d8c, the v0.5d build; v0.5c carries the 269-row roster without import batch 5): **359 rows, 132 models,
159 bodies** (morning: 193 rows, 70 models, 78 bodies). Held for the overnight import (pre-tested): Grebe and Sanderling
diesel units, the Harrier, the saloon car, the steel mineral wagon, the electric ferry (367 rows, 137 models, 167
bodies with them).

Models / bodies on sale per decade on main, from `tools/content/fleet_check.py --table`:

| Mode | Duty | 1850s | 1860s | 1870s | 1880s | 1890s | 1900s | 1910s | 1920s | 1930s | 1940s | 1950s | 1960s | 1970s | 1980s | 1990s | 2000s | 2010s | 2020s | 2030s | 2040s |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| air | airliner | - | - | - | - | - | - | 1/1 | 2/2 | 5/5 | 6/6 | 6/6 | 6/6 | 5/5 | 6/6 | 6/6 | 6/6 | 4/4 | 3/3 | 4/4 | 5/5 |
| rail | coach | 2/2 | 2/2 | 2/2 | 4/4 | 4/4 | 2/2 | 2/2 | 2/2 | 4/4 | 4/4 | 2/2 | 3/3 | 4/4 | 3/3 | 3/3 | 3/3 | 3/3 | 2/2 | 1/1 | 1/1 |
| rail | express | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 | 3/3 | 3/3 | 2/2 | 1/1 | - | - | - | - | - | - | - | - |
| rail | freight | - | - | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 | 2/2 | 2/2 | 1/1 | 2/2 | 2/2 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 |
| rail | high_speed | - | - | - | - | - | - | - | - | - | - | - | - | - | - | 1/3 | 1/3 | 1/3 | 1/3 | 1/3 | 2/6 |
| rail | local | - | - | - | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 | 1/1 | 1/1 | 1/1 | - | - | - | - | - | - | - | - |
| rail | maglev | - | - | - | - | - | - | - | - | - | - | - | - | - | - | - | 1/1 | 1/1 | 1/1 | 1/1 | 2/4 |
| rail | mixed | 1/1 | 2/2 | 2/2 | 2/2 | 2/2 | 2/2 | 1/1 | 1/1 | 1/1 | 2/2 | 4/4 | 5/5 | 3/3 | 3/3 | 3/3 | 4/4 | 3/3 | 2/2 | 2/2 | 2/2 |
| rail | suburban | - | - | - | - | - | - | - | - | 1/3 | 1/3 | 1/3 | 1/3 | 2/6 | 1/3 | 1/3 | 2/6 | 2/6 | 1/3 | 1/3 | 2/6 |
| rail | tender | 2/2 | 3/3 | 4/4 | 4/4 | 4/4 | 4/4 | 4/4 | 5/5 | 6/6 | 6/6 | 5/5 | 4/4 | - | - | - | - | - | - | - | - |
| rail | trip | - | - | - | - | - | - | - | - | - | - | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | - | - | - | - |
| rail | wagon | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 11/9 | 20/16 | 20/16 | 9/7 | 9/7 | 9/7 | 9/7 | 9/7 | 9/7 | 9/7 |
| road | coach_road | - | - | - | - | - | - | 1/1 | 1/1 | 1/1 | - | 1/1 | 1/1 | 1/1 | 2/2 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | - |
| road | lorry | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 2/7 | 3/8 | 4/14 | 3/13 | 2/9 | 2/9 | 4/12 | 4/12 | 3/5 | 4/6 | 3/4 | 2/3 | 2/2 | 2/2 | 3/3 |
| road | mail | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 | 1/1 | 2/2 | 1/1 | 1/1 | 2/2 | 1/1 | 1/1 | 2/2 | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 |
| road | town_bus | 1/1 | 1/1 | 1/1 | 1/1 | 1/1 | 2/2 | 2/2 | 3/3 | 3/3 | 2/2 | 3/3 | 3/3 | 2/2 | 2/2 | 3/3 | 3/3 | 2/2 | 3/3 | 3/3 | 5/5 |
| water | freight_water | 2/2 | 3/3 | 3/3 | 3/3 | 3/3 | 4/5 | 4/5 | 3/4 | 4/6 | 2/4 | 2/4 | 5/8 | 5/7 | 4/5 | 5/6 | 5/6 | 5/6 | 6/7 | 6/7 | 7/8 |
| water | mail | 1/1 | 1/1 | 1/1 | 2/2 | 2/2 | 2/2 | 2/2 | 2/2 | 1/1 | 1/1 | 1/1 | 1/1 | - | - | - | - | - | - | - | - |
| water | passenger | 1/1 | 1/1 | 1/1 | 2/2 | 3/3 | 3/3 | 3/3 | 3/3 | 2/2 | 2/2 | 2/2 | 4/4 | 2/2 | 2/2 | 3/3 | 3/3 | 3/3 | 2/2 | 2/2 | 2/2 |

Still not good enough: rail **local** has nothing between the Dipper (to 1965) and the held Grebe and Sanderling, and
nothing after 2035 (the Wagtail is not built); **freight engines** after 1970 are the Buzzard alone (the mixed-traffic
Raven, Heron, Shrike and Curlew do the rest); one coach model in the 2030s-40s; wagons still two generations (the
mineral wagon is held, the 2005 wagons not built); the Skimmer (2046) is art-air's overnight work.

## 0.1 Where fleet stands and the next round

**Balance** (`tools/content/fleet_value.py`): every fifth year it plays routes of every mode and cargo (rail plain or
wired, level or hilly, short or long platforms; road; canal, river or sea; each size of airport; short to long, little
to much to carry), buys as many of each design as pay their way, and keeps the most profitable. After tonight's pass
**all 132 models win some route in their years** (33 did not: the units were dearer per seat than a locomotive and
coaches, the early aircraft and the jumbo dearer per seat than the twin, the container ships dearer per box than the
bulk coaster, the light lorry and the carrier's wagon too small). The decades game from 1850 to 2050 on a county
(autopilot, `--until 2050`, map of 1850) runs through: money grows smoothly from ¤86k in 1860 to ¤2.2m in 2050, no
era runs away; it buys Lapwing, Plover, Dotterel, Kestrel, Osprey, Bittern, Goshawk, Hobby, Jackdaw, Fieldfare,
Heron, Buzzard, Peregrine, Shrike, the maglevs, Rook and Tern as their eras come (it always takes the fastest or the
strongest, so it is a stress test, not a player).

What the value check still shows: on the road the **newest big lorry of each era wins most routes** (Barlow in the
1930s, Dunmore in the 1960s, Carrow in the 1970s-80s, Meridian in the 2000s): incomes are large against running
costs, so speed and size beat cheapness. That is partly the wanted urge to replace, but the small and cheap lorries
only win thin routes. A calmer fix than retuning each lorry is the economy's own ratio of income to running cost
(spec 07/12), which is not the roster's to change alone.

**The buy windows**: reviewed `interface`'s (pass5/interface): columns instead of free text, a per-tonne or per-seat
figure, chips that do not overflow (cargo as a compact choice limited to the line's cargoes), counts on duty chips,
a tag on every row, "replaced by" on leaving rows. Sent to `interface`.

**Held for the overnight import** (pre-tested; release = drop the ids from `tools/content/fleet_hold.txt`, run
`fleet_rows.py` and `road_roster.py --write`, bless, ctest): Grebe (`dmu_1956_a_*`), Sanderling (`dmu_1985_a_*`),
Harrier (`hst_1976_a_power*`), saloon car, steel mineral wagon, electric ferry.

### The next round, per artist (the thin spots of the table above)

**`art-trains`** (in order):
1. Release only (built): Grebe, Sanderling, Harrier, saloon car, mineral wagon.
2. **Pochard railbus** `dmu_1958_railbus_a`, 1958-1975: one four-wheel car, cab both ends, 45 seats, the cheapest
   local train (local rail 1966-84 has only the Grebe).
3. **Whimbrel** Co-Co freight diesel `loco_diesel_1998_freight_a`, 1998-2045: the modern freight workhorse, less
   power than the Buzzard but cheap to run and reliable (a second freight engine after 1970).
4. **Snipe** electric freight locomotive `loco_electric_1985_freight_a`, 1985-2035, needs wires: heavy freight under
   the wires.
5. **Ptarmigan** electric express locomotive `loco_electric_1974_express_a`, 1974-2010, needs wires, 175 km/h
   (express after 1960 is only the high-speed sets).
6. **Peewit** express diesel `loco_diesel_1961_express_a`, 1961-1985: fast, dear, temperamental.
7. **Dunnock** outer-suburban electric unit `emu_1988_a_cab/_mid/_cab_rear`, 1988-2030: a second suburban unit.
8. **Wagtail** bi-mode unit `dmu_2018_a_cab/_mid/_cab_rear`, 2018-: local after 2035.
9. Wagons: steel van `wagon_van_1930_a` and steel tank `wagon_tank_1930_a` (1925-1985); then modern wagons
   2005-: intermodal flat `wagon_intermodal_2005_a`, box `wagon_box_2005_a`, tank `wagon_tank_2005_a`, hopper
   `wagon_hopper_2005_a` (a third and fourth generation).
10. **Double-deck coach** `coach_dd_2032_a`, 2032-: a second loco-hauled coach for the 2030s-40s.

**`art-road`**:
1. **Tolland** modern rigid lorry `lorry_2012_a` (+ tipper, box), 2010-2045: a second rigid after the Brackley.
2. **Fenwold midibus** `bus_2006_midi_a`, 2005-2040: small and cheap for thin town routes.
3. **Penrose double-deck coach** `coach_2010_dd_a`, 2010-: a second motor coach.
4. A light mail van 1975-2010 `van_1978_a` (one mail van per decade today).

**`art-air`**:
1. **Skimmer** blended wing `aircraft_2046_bwb_a` (overnight list already).
2. **Skylark** new-generation narrowbody `aircraft_2018_narrowbody_a`, 2018-: 180 seats, paved 140, cheap to run
   (the 2020s have three types).

**`art-ships`**: nothing urgent; every decade has 3-8 hulls. If time: a 1990s motor coaster `ship_coaster_1992_a`
(river, 1,200 t) between the 1935 coaster and the hydrogen one.

Numbers for each will go into `tools/content/fleet_rows.py` and `road_roster.py` before the art lands, as today.

## 1. What exists today (main of 2026-11-15)

193 rows: 58 rail, 57 road, 72 water, 6 air. One row is one buyable thing; road vehicles and ships have
one row per cargo, so rows overstate the choice. Per decade, a cell is
**rows / models / distinct bodies** on sale at any time in that decade. A "model" is one name (all its
cargo rows and the cars of one unit together); a "body" is one mesh.

| Mode | 1850s | 60s | 70s | 80s | 90s | 1900s | 10s | 20s | 30s | 40s | 1950s | 60s | 70s | 80s | 90s | 2000s | 10s | 20s | 30s | 40s |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Rail engines and units | 0 | 0 | 0 | 1/1/1 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 | 3/3/3 | 2/2/2 | 2/2/2 | 2/2/2 | 5/3/5 | 5/3/5 | 7/4/7 | 13/8/13 | 12/7/12 | 8/5/8 | 8/5/8 | 17/9/17 |
| Rail coaches | 0 | 0 | 0 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 | 3/3/3 | 3/3/3 | 1/1/1 | 2/2/2 | 2/2/2 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 1/1/1 | 0 | 0 |
| Rail wagons (all cargoes) | 0 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 12/10/8 | 24/19/15 | 24/19/15 | 12/9/7 | 12/9/7 | 12/9/7 | 12/9/7 | 12/9/7 | 12/9/7 | 12/9/7 |
| Road | 0 | 0 | 0 | 0 | 0 | 13/2/2 | 13/2/2 | 26/4/4 | 27/5/5 | 14/3/3 | 15/4/4 | 29/6/7 | 27/5/5 | 15/4/4 | 28/5/6 | 27/5/5 | 14/3/3 | 14/3/3 | 14/3/3 | 15/4/4 |
| Water | 20/3/3 | 20/3/3 | 20/3/3 | 22/4/4 | 22/4/4 | 34/5/5 | 34/5/5 | 26/4/4 | 36/4/4 | 26/3/3 | 26/3/3 | 39/5/5 | 26/4/4 | 14/3/3 | 14/3/3 | 14/3/3 | 14/3/3 | 14/3/3 | 14/3/3 | 26/4/4 |
| Air | 0 | 0 | 0 | 0 | 0 | 0 | 1/1/1 | 1/1/1 | 2/2/2 | 2/2/2 | 2/2/2 | 3/3/3 | 2/2/2 | 2/2/2 | 2/2/2 | 2/2/2 | 1/1/1 | 1/1/1 | 1/1/1 | 2/2/2 |

The same by role (models on sale in the decade; a dash is none). Rail engines and units:

| Role | 1850-79 | 1880s | 90s | 1900s | 10s | 20s | 30s | 40s | 50s | 60s | 70s | 80s | 90s | 2000s | 10s | 20s | 30s | 40s |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Express passenger engine | - | - | 1 | 1 | 1 | 1 | 2 | 2 | 1 | - | - | - | - | - | - | - | - | - |
| Mixed traffic engine (diesel, electric) | - | - | - | - | - | - | - | - | 1 | 2 | 2 | 2 | 2 | 4 | 3 | 2 | 2 | 2 |
| Heavy freight engine | - | - | - | - | - | - | - | - | - | - | - | - | - | - | - | - | - | 1 |
| Tank engine (local, light goods) | - | 1 | 1 | 1 | 1 | 1 | 1 | - | - | - | - | - | - | - | - | - | - | - |
| Multiple unit (local, suburban) | - | - | - | - | - | - | - | - | - | - | 1 | 1 | 1 | 2 | 2 | 1 | 1 | 2 |
| High-speed set | - | - | - | - | - | - | - | - | - | - | - | - | 1 | 1 | 1 | 1 | 1 | 2 |
| Maglev | - | - | - | - | - | - | - | - | - | - | - | - | - | 1 | 1 | 1 | 1 | 2 |

Road (models; bodies in brackets where they differ): buses 1 or 2 per decade from 1905 (one
single-decker 1905-34 and 1995-, otherwise one double-decker at a time), lorries 1 or 2 per decade
from 1900 (one generation at a time except in the overlaps: 4 bodies for 48 rows), mail vans one per
decade from 1930 (three bodies, all called "Post van"), the 2045 pod. Water: narrowboat, sailing
barge, paddle packet, steam launch, motor barge, steel motor barge, motor coaster, ferry, container
feeder, hydrogen coaster: 10 hulls behind 72 rows (one row per cargo). Air: six types, one or two on
sale at any time.

**How many are really different, to look at and to run.** Every rail model has its own body and its
own numbers. Within road and water, the cargo rows of one model are identical in shape and numbers
except capacity (a coal tipper and an oil tanker are the same flatbed). Several rows differ from their
neighbour only in a number: the three "Post van"s, the narrowboat and the sailing barge (both slow
canal craft of the same years), the motor barge and the steel motor barge (14 against 16 km/h, 350
against 400 t).

## 2. The gaps (sent to the plan 2026-11-15)

Ordered by how much they hurt a player.

1. **No locomotive before 1880, although a game may start in any year from 1850.** Wagons are on
   sale from 1860 with nothing to pull them; coaches from 1880. A railway game started in 1850-1879
   has no railway.
2. **No engine at all for ordinary track in 1956 and 1957** (the Hobby ends 1955, the Raven starts
   1958).
3. **Never more than one engine per job.** Before 1958 the whole choice is one express engine and one
   tank engine (two engines in a 1905 game, the default decades start). There has never been a
   steam goods engine, a heavy freight engine before 2040, a shunter, a diesel railcar or diesel
   unit, an interwar electric unit, or a diesel express.
4. **One coach at a time, and none after 2025**: from 2026 a locomotive cannot haul a passenger
   train (the 1966 coach is the last). No mail vehicle on rail after 1945 (the brake coach ends).
5. **Wagons: two generations in 190 years** (four-wheelers 1860-1975, bogie wagons 1965 on), one
   body per cargo, so a 2040 freight train looks like a 1970 one.
6. **Road: nothing before 1900** (no horse buses, carriers' carts or mail carts in a game that starts
   in 1850), **one lorry and one bus per generation**, 4 lorry bodies behind 48 rows, three mail vans
   with the same name, **nothing new between 1995 and 2040** (no electric bus or lorry), no motor
   coach, no single-deck bus 1935-1994, no light lorry beside the heavy one.
7. **Air: from 2001 to 2039 the only aircraft on sale is the 300-seat widebody**, which needs a
   250-tile paved runway: small and medium airports have nothing to fly for 39 years. Before 1933
   one type at a time; never a small, medium and large side by side.
8. **Water: no river freight 1850-1934 and 1976-2039**, no sea freight but containers (goods only),
   no tanker, no passenger boat 1961-1964 or after 2040, no mail after 1960. Most hulls run alone in
   their role.
9. **Names collide across modes**: Kestrel is a 4-4-0 and an articulated lorry, Wren a tank engine
   and a biplane, Swift a maglev and a jet.
10. **The data cannot yet say what a model is for.** There is no field for a model's duty (express,
    local, freight...), its successor, its maker or which tender it takes: the buy window offers the
    first tender on sale with any steam engine, and "Replace with" proposes simply the newest engine,
    which with a bigger roster would offer a shunter as the replacement for an express.

## 3. The roster we want

### 3.1 Rules

- **Every decade, every role: two to four real choices**, each with a character a player can say in
  one line: fast and dear against slow and cheap, strong against economical, big against small,
  reliable against new and temperamental (lower reliability, the teething years), a specialist against
  an all-rounder. Old and new overlap by 5 to 20 years, so a fleet is always mixed.
- **Told apart by shape at the game camera**, not by paint: wheel arrangement, tender or tank, cab
  position, number of decks, bonnet or cab-over, rigid or articulated, high wing or low wing, number of
  engines. A recolour or a different number is not a new model.
- **Names are unique across the whole roster** (section 2, gap 9). Rail classes are named after birds
  of field, shore and moor; aircraft after seabirds and birds of the air; road vehicles after their
  makers; vessels by their type. Makers are invented (3.6).
- **What a model is for is data** (new keys, section 6.3): `duty` (the role the buy window filters
  on), `successor` (what "Replace with" offers), `tender` (which tender a steam engine takes) and
  `maker`.

Numbers below are targets: speed in km/h, power in kW at the rail, price and running cost per year
in ¤ (base, as in the data). "New" means a new body to build; "exists" an asset we have; "borrow" an
interim asset (section 5).

### 3.2 Rail: engines and units

| Class | Type | Maker | Years | Duty | Character | km/h | kW | Price | Run | Body |
|---|---|---|---|---|---|---|---|---|---|---|
| Lapwing | 2-2-2 single-driver tender engine | Ashby & Kell | 1850-1885 | express | fast and light: one big driving wheel, weak on hills and with long trains | 80 | 220 | 4,800 | 800 | new |
| Dunlin | 0-4-2 tender engine | Northgate Works | 1850-1890 | mixed | slow, cheap, pulls anything at a walk | 50 | 200 | 3,800 | 650 | new |
| Plover | 2-4-0 tender engine | Ashby & Kell | 1865-1905 | mixed | the all-rounder of its day | 85 | 320 | 5,600 | 950 | new |
| Dotterel | 0-6-0 tender goods engine | Calderbank Foundry | 1878-1930 | freight | the classic goods engine: slow, strong, cheap to run | 55 | 380 | 6,000 | 950 | new |
| Wren | 0-6-0 tank engine | Northgate Works | 1880-1935 | local | short trains, runs either way, no tender | 60 | 300 | 5,500 | 900 | exists |
| Kestrel | 4-4-0 express | Ashby & Kell | 1895-1940 | express | fast with light trains | 100 | 560 | 8,500 | 1,400 | exists |
| Osprey | 4-6-0 mixed traffic | Northgate Works | 1906-1960 | mixed | the workhorse: good at everything, best at nothing | 105 | 900 | 11,000 | 1,700 | new |
| Bittern | 2-8-0 heavy freight | Calderbank Foundry | 1911-1965 | freight | long heavy trains at low speed | 70 | 1,000 | 12,500 | 1,900 | new |
| Goshawk | 4-6-0 big express | Ashby & Kell | 1922-1958 | express | fast and heavy, dear to run | 135 | 1,300 | 14,000 | 2,200 | new |
| Starling | 3-car electric unit | Harrowfield Electric | 1930-1975 | suburban | needs wires; quick to start, cheap per seat | 90 | 3 x 250 | 3 x 6,000 | 3 x 600 | new |
| Dipper | streamlined diesel railcar | Brennock Engineering | 1934-1965 | local | one car, either way, fast and small, any track | 120 | 300 | 9,000 | 1,100 | new |
| Hobby | 4-6-2 streamliner | Ashby & Kell | 1937-1960 | express | the fastest steam, temperamental (reliability 880) | 160 | 1,900 | 16,000 | 2,600 | exists |
| Redstart | 2-6-0 standard mixed traffic | Northgate Works | 1946-1966 | mixed | plain, reliable, cheap to run | 100 | 950 | 12,000 | 1,500 | new |
| Fieldfare | 2-10-0 heavy freight | Calderbank Foundry | 1952-1968 | freight | the last and strongest steam | 80 | 1,500 | 17,000 | 2,300 | new |
| Moorhen | 0-6-0 diesel shunter | Brennock Engineering | 1952-2000 | trip | very slow, very strong at a start, cheapest to run | 45 | 300 | 7,000 | 600 | new |
| Grebe | 2-car diesel unit | Brennock Engineering | 1956-2000 | local | the branch-line unit: any track, cheap | 110 | 2 x 180 | 2 x 7,500 | 2 x 800 | new |
| Raven | Co-Co diesel | Brennock Engineering | 1958-2005 | mixed | big, heavy, goes anywhere | 120 | 1,100 | 18,000 | 2,200 | exists |
| Jackdaw | Bo-Bo diesel | Brennock Engineering | 1959-1995 | mixed | small diesel: cheaper and lighter than the Raven, weaker | 120 | 750 | 13,000 | 1,500 | new |
| Heron | Bo-Bo electric | Harrowfield Electric | 1966-2010 | mixed | needs wires; fast, cheap to run | 160 | 1,800 | 16,000 | 1,500 | exists |
| Kittiwake | 4-car electric unit | Harrowfield Electric | 1970-2010 | suburban | needs wires | 150 | 4 x 600 | 4 x 9,000 | 4 x 900 | exists |
| Harrier | diesel high-speed set, power car each end | Northgate Works | 1976-2015 | express | 200 km/h on ordinary track, no wires: dear | 200 | 2 x 1,700 | 2 x 38,000 | 2 x 3,500 | new |
| Buzzard | Co-Co heavy freight diesel | Calderbank Foundry | 1976-2030 | freight | the strongest diesel, slow-ish, thirsty | 130 | 2,400 | 28,000 | 3,000 | new |
| Sanderling | 2-car diesel unit | Vale Traction | 1986-2035 | local | the modern branch unit | 120 | 2 x 300 | 2 x 10,000 | 2 x 900 | new |
| Peregrine | electric high-speed set | Orrin Rail | 1995-2045 | high speed | needs high-speed track | 300 | 2 x 4,000 | 2 x 40,000 | 2 x 4,000 | exists |
| Shrike | electric locomotive | Harrowfield Electric | 2000-2045 | mixed | needs wires; very strong | 160 | 5,600 | 26,000 | 1,700 | exists |
| Curlew | modern diesel | Vale Traction | 2005- | mixed | any track | 160 | 2,200 | 24,000 | 2,400 | exists |
| Linnet | 4-car electric unit | Vale Traction | 2005-2045 | suburban | needs wires | 160 | 4 x 800 | 4 x 15,000 | 4 x 1,100 | exists |
| Needle | maglev | Orrin Rail | 2008-2044 | maglev | the first maglev | 430 | | | | exists |
| Wagtail | 3-car bi-mode unit | Vale Traction | 2018- | local | electric under wires, diesel without: runs anywhere, dear | 160 | 3 x 450 | 3 x 15,000 | 3 x 1,300 | new |
| Rook | driverless electric freight | Orrin Rail | 2040- | freight | needs wires; tireless, cheapest per tonne | 160 | 6,000 | 30,000 | 1,500 | exists |
| Avocet | 4-car electric unit | Orrin Rail | 2040- | suburban | needs wires | 160 | 4 x 900 | | | exists |
| Tern | electric high-speed set | Orrin Rail | 2040- | high speed | | 300 | | | | exists |
| Swift | maglev | Orrin Rail | 2045- | maglev | | 450 | | | | exists |

Engines a player can choose between, per decade (with the new classes): 1850s 2, 1860s 3, 1870s 4,
1880s 5, 1890s 5, 1900s 5, 1910s 5, 1920s 6, 1930s 8, 1940s 7, 1950s 11, 1960s 10, 1970s 9, 1980s 10,
1990s 10, 2000s 12, 2010s 11, 2020s 9, 2030s 9, 2040s 10. Every decade has an express or fast choice,
a mixed traffic choice and a freight choice for ordinary track, and from 1930 a unit or railcar.

Tenders: one per family, not one per engine: `tender_early_a` (four- and six-wheel, Lapwing, Dunlin,
Plover, Dotterel), `tender_a` (Kestrel, exists), `tender_large_a` (Osprey, Bittern, Goshawk),
`tender_stream_1937_a` (Hobby, exists), `tender_late_a` (Redstart, Fieldfare).

### 3.3 Rail: coaches, vans, wagons

| Model | Maker | Years | Character | Seats or load | Body |
|---|---|---|---|---|---|
| Four-wheel carriage (and its brake) | Saltmarsh C&W | 1850-1895 | small, light, cheap: what the early engines can pull | 24 / mail 10 | new |
| Valley compartment coach (and brake) | Saltmarsh C&W | 1880-1945 | the standard bogie coach | 40 / mail 40 | exists |
| Saloon car | Saltmarsh C&W | 1905-1960 | fewer, dearer seats: fare 1400 | 28 | new |
| Steel-panelled coach | Saltmarsh C&W | 1935-1975 | the interwar standard | 60 | exists |
| Bogie mail van (`coach_mail_1935_a`) | Saltmarsh C&W | 1935-2015 | the travelling post office: mail after the brake coach | mail 60 | new |
| Blue-and-grey coach | Saltmarsh C&W | 1966-2025 | the cold-war standard | 72 | exists |
| Intercity coach (`coach_1995_a`) | Saltmarsh C&W | 1976- | for the Harrier (its trailers), Shrike and Curlew: 200 km/h, quiet | 76 | new |

Wagons: four generations instead of two, each a choice of cheap and small against big and dear while
they overlap. Four-wheelers 1850-1975 (exist; from 1850, not 1860), **steel four-wheelers 1925-1985**
(the steel mineral wagon `wagon_mineral_1930_a` for coal first; a steel van and tank later), bogie wagons 1965- (exist), **modern
high-capacity wagons 2005-** (box, intermodal, tank: new, 3 bodies). The brake van goes with the
four-wheelers (to 1975), as it did.

### 3.4 Road

| Model | Maker | Years | Duty | Character | km/h | Load | Price | Run | Body |
|---|---|---|---|---|---|---|---|---|---|
| Horse omnibus | Hobday & Sons | 1850-1914 | town bus | the only bus for 55 years: slow, cheap | 10 | 22 | 600 | 220 | new (horses from life) |
| Carrier's wagon | Hobday & Sons | 1850-1920 | lorry | two horses, 3 t | 8 | 3 t | 500 | 180 | new (horses) |
| Mail cart | Hobday & Sons | 1850-1915 | mail | one horse, quick | 12 | 8 bags | 400 | 150 | new (horses) |
| Thornbury steam wagon | Thornbury | 1900-1934 | lorry | heavy for its day, slow | 20 | 6 t | 1,800 | 260 | exists |
| Ashcombe motor omnibus | Ashcombe | 1905-1934 | town bus | | 30 | 34 | 1,900 | 520 | exists |
| Pelham light lorry (and mail van) | Pelham | 1912-1935 | lorry, mail | small and quick against the steam wagon | 35 | 3 t / 12 bags | 2,000 | 380 | new |
| Ashcombe charabanc | Ashcombe | 1913-1930 | coach | open excursion coach, quick, fare 1100 | 40 | 28 | 2,200 | 500 | new |
| Selwood saloon bus | Selwood | 1922-1950 | town bus | single-deck: quicker and cheaper than a double-decker, fewer seats | 55 | 32 | 2,600 | 600 | new |
| Barlow lorry (and mail van) | Barlow | 1926-1970 | lorry, mail | the bonneted standard | 50 | 8 t | 3,400 | 420 | exists |
| Tamar double-decker | Tamar | 1928-1962 | town bus | | 50 | 56 | 3,600 | 900 | exists |
| Hallam eight-wheeler | Hallam | 1946-1975 | lorry | heavy, slow, cheapest per tonne | 50 | 15 t | 6,000 | 800 | new |
| Penrose motor coach | Penrose | 1950-1985 | coach | fast between towns, fare 1150 | 90 | 41 | 5,500 | 1,100 | new |
| Corrie double-decker | Corrie | 1956-1984 | town bus | | 65 | 64 | 5,200 | 1,250 | exists |
| Dunmore cab-over lorry (and mail van) | Dunmore | 1960-1990 | lorry, mail | quick rigid, 10 t | 80 | 10 t / 30 bags | 5,000 | 700 | new (van exists) |
| Carrow articulated lorry | Carrow | 1966-2004 | lorry | big | 80 | 22 t | 8,500 | 950 | exists (was "Kestrel") |
| Linton rear-engined double-decker | Linton | 1968-2004 | town bus | | 80 | 74 | 7,000 | 1,650 | exists |
| Brackley rigid lorry | Brackley | 1984-2015 | lorry | quick, 14 t | 90 | 14 t | 7,500 | 850 | new |
| Orwell express coach | Orwell | 1985-2035 | coach | motorway coach, fare 1150 | 110 | 49 | 12,000 | 1,700 | new |
| Meridian articulated lorry (and mail van) | Meridian | 1995- | lorry, mail | | 90 | 30 t / 40 bags | 11,000 | 1,150 | exists |
| Fenwold low-floor bus | Fenwold | 1995- | town bus | | 90 | 70 | 9,200 | 1,900 | exists |
| Fenwold articulated bus | Fenwold | 1998-2040 | town bus | bendy: the most seats, slow to load | 80 | 110 | 14,000 | 2,200 | new |
| Sorrel electric lorry | Sorrel | 2022- | lorry | cheap to run, short life, 12 t | 90 | 12 t | 14,000 | 500 | new |
| Fenwold electric bus | Fenwold | 2024- | town bus | quiet, cheap to run, dear | 90 | 70 | 13,000 | 700 | new |
| Glide autonomous pod | Glide | 2040- | town bus | | 60 | 8 | 2,600 | 260 | exists |
| Driverless lorry, bus, van | Meridian | 2040- | lorry, town bus, mail | no driver: cheapest to run | 100 | 32 t / 60 / 60 | | | new |

Lorries carry every cargo as today; their cargo bodies (tipper, sheeted bulk, tanker, timber, box or
flat) are `art-road`'s and make one model look right for what it carries. They are not counted as
models.

### 3.5 Water

| Hull | Years | Waters | Character | km/h | Load | Body |
|---|---|---|---|---|---|---|
| Narrowboat | 1850-1935 | canal | horse-drawn, tiny, cheapest | 6 | 30 t | exists |
| Sailing barge | 1850-1914 | canal | bigger, a little faster | 8 | 80 t | exists |
| Paddle packet | 1850-1925 | river | passengers and mail | 22 | 250 / 40 | exists |
| Steam collier | 1860-1935 | river | the first river freighter: bulk | 15 | 300 t | new |
| Steam launch | 1880-1960 | canal | river bus | 12 | 60 / 20 | exists |
| River steamer | 1895-1960 | river | passenger steamer, big and slow | 20 | 400 | new |
| Motor barge (and tanker barge) | 1905-1965 | canal | | 14 | 350 t / 300 kl | exists (tanker: variant) |
| Motor coaster (and coastal tanker) | 1935-1975 | river | | 22 | 750 t / 650 kl | exists (tanker: variant) |
| Bulk coaster (and product tanker) | 1960-2040 | river | fills 1976-2039 | 22 | 1,500 t / 1,200 kl | new |
| Steel motor barge (and tanker barge) | 1965- | canal | | 16 | 400 t | exists (tanker: variant) |
| Ferry | 1965-2040 | sea | | 37 | 600 | exists |
| Hydrofoil | 1965-2010 | river | fast and dear, small | 60 | 150 | new |
| Container feeder | 1975- | sea | goods only | 33 | 4,000 | exists |
| Container barge | 1990- | canal | goods by canal | 14 | 600 | new |
| Water bus | 1998- | canal | the modern river bus | 20 | 100 | new |
| Electric push convoy | 2025- | canal | two lighters pushed: biggest canal load | 12 | 1,200 t | new |
| Electric ferry | 2035- | sea | | 35 | 800 | new |
| Hydrogen coaster | 2040- | river | | 30 | 3,000 t | exists |

Mail by water ends with the steam launch (1960), as it did.

### 3.6 Air

| Type | Id | Years | Seats / bags | Runway | Character | Body |
|---|---|---|---|---|---|---|
| Pipit biplane | `aircraft_1922_biplane_a` | 1919-1940 | 4 / 10 | grass 40 | (was "Wren") | exists |
| Ibis trimotor | `aircraft_1928_trimotor_a` | 1926-1945 | 12 / 20 | grass 44 | high wing, three engines, rugged | new |
| Chough feeder | `aircraft_1933_feeder_a` | 1932-1955 | 8 / 10 | grass 36 | small twin biplane for short fields | new (late) |
| Merlin twin | `aircraft_1934_twin_a` | 1933-1960 | 16 / 30 | grass 48 | | exists |
| Bustard airliner | `aircraft_1932_large_a` | 1931-1950 | 38 / 40 | grass 48 | four engines, big and slow | new (late) |
| Fulmar propliner | `aircraft_1947_propliner_a` | 1946-1968 | 60 / 60 | paved 100 | four engines, pressurised | new |
| Corvid turboprop | `aircraft_1953_turboprop_a` | 1952-1982 | 76 / 80 | paved 100 | | exists |
| Gannet jet | `aircraft_1958_quadjet_a` | 1958-1985 | 150 / 150 | paved 200 | four jets, fast, thirsty | new (late) |
| Puffin commuter | `aircraft_1962_commuter_a` | 1960-2000 | 44 / 40 | grass 48 | high wing, small fields | new |
| Skua jet | `aircraft_1966_jet_a` | 1965-2000 | 110 / 120 | paved 180 | (was "Swift") | exists |
| Pelican jumbo | `aircraft_1971_jumbo_a` | 1970-2010 | 380 / 400 | paved 200 | the most seats | new |
| Kite narrowbody | `aircraft_1989_narrowbody_a` | 1988-2040 | 160 / 150 | paved 140 | the mainstay | new |
| Albatross widebody | `aircraft_1994_widebody_a` | 1993-2045 | 300 / 300 | paved 250 | | exists |
| Shearwater regional | `aircraft_1996_regional_a` | 1995-2040 | 80 / 60 | paved 100 | | new |
| Swallow electric commuter | `aircraft_2038_ecommuter_a` | 2035- | 19 / 10 | grass 40 | quiet, cheap to run, short range | new |
| Petrel clean airliner | `aircraft_2042_clean_a` | 2040- | 180 / 150 | paved 100 | | exists |
| Skimmer blended wing | `aircraft_2046_bwb_a` | 2046- | 450 / 400 | paved 250 | | new (late) |

Every decade from 1930 then has a small, a medium and a large type where history had them. Runways are set to
the airport layouts: grass 48 tiles fits the airfield, paved 100 the airport, 200 the city airport, 280 the
international one, so each size of airport has something to fly in every era.

### 3.7 Makers

All invented. Rail: Ashby & Kell (express engines, 1850-1960), Northgate Works (a railway's own
works: mixed traffic and tanks), Calderbank Foundry (freight engines, steam to diesel), Harrowfield
Electric (electrics, 1930-2045), Brennock Engineering (diesels and railcars, 1934-2005), Vale Traction
(modern diesels and units), Orrin Rail (high speed, maglev, driverless), Saltmarsh Carriage & Wagon
(coaches and wagons). Road: Hobday & Sons (horse-drawn), Thornbury, Ashcombe, Pelham, Selwood,
Barlow, Tamar, Hallam, Penrose, Corrie, Dunmore, Carrow, Linton, Brackley, Orwell, Meridian, Fenwold,
Sorrel, Glide.

## 4. What the artists build, in order

One list per artist, most valuable first: the eras and roles players spend most time in (a game
from 1905 is the default; freight is most of the money), and the cheapest wins (a shared chassis with
a truly different body counts, a recolour does not). Each artist merges this with the rebuilds of what
exists into one order; the merged order is theirs to keep in their report.

**`art-trains`**

1. Dotterel 0-6-0 goods engine with `tender_early_a` (1878-1930): the second engine of a 1905 game and the first freight engine.
2. Osprey 4-6-0 mixed traffic with `tender_large_a` (1906-1960).
3. Lapwing 2-2-2 and Dunlin 0-4-2 (1850-1890, both on `tender_early_a`) and the four-wheel carriage and its brake: makes 1850-1879 playable.
4. Bittern 2-8-0 heavy freight (1911-1965, `tender_large_a`).
5. Dipper diesel railcar (1934-1965) and Starling three-car electric unit (1930-1975).
6. Jackdaw Bo-Bo diesel (1959-1995) and Moorhen diesel shunter (1952-2000).
7. Grebe two-car diesel unit (1956-2000).
8. Goshawk 4-6-0 express (1922-1958, `tender_large_a`).
9. Buzzard heavy freight diesel (1976-2030).
10. Harrier diesel high-speed set: power car, rear power car (trailers borrow the blue-and-grey coach at first).
11. Bogie mail van (1935-2015) and saloon car (1905-1960).
12. Redstart 2-6-0 and Fieldfare 2-10-0 with `tender_late_a` (1946-1968).
13. Plover 2-4-0 (1865-1905).
14. Sanderling (1986-2035) and Wagtail (2018-) units; the intercity coach (1998-).
15. Steel four-wheel wagons (1925-1985: mineral, van, tank); modern wagons (2005-: box, intermodal, tank).

**`art-road`** (after the cargo bodies already under way)

1. Hallam eight-wheeler (1946-1975).
2. Selwood single-deck saloon bus (1922-1950).
3. Penrose motor coach (1950-1985).
4. Pelham light lorry and its mail van (1912-1935).
5. Dunmore cab-over lorry (1960-1990).
6. Orwell express coach (1985-2035).
7. Horse omnibus, carrier's wagon and mail cart (1850-1920): the horses from the life system (`prop_life_cart_*`), agreed with `art-people` and `roads-engine`.
8. Brackley rigid lorry (1984-2015).
9. Fenwold articulated bus (1998-2040).
10. Sorrel electric lorry and Fenwold electric bus (2022-).
11. Driverless lorry, bus and van (2040-).
12. Ashcombe charabanc (1913-1930).

Cut first if time runs short: the scenery cars before any of 1 to 6, then 12, 11, 10.

**`art-ships`**

1. Tanker variants of the motor barge, the steel motor barge and the motor coaster (their oil and fuel rows).
2. Steam collier (1860-1935): river freight before 1935.
3. Bulk coaster and its product-tanker variant (1960-2040): river freight 1976-2039.
4. River steamer (1895-1960).
5. Water bus (1998-).
6. Hydrofoil (1965-2010).
7. Container barge (1990-).
8. Electric push convoy (2025-) and electric ferry (2035-).

**`art-air`** (after the livery system on the six)

1. Kite narrowbody (1988-2040): today 2001-2039 has only the widebody.
2. Fulmar propliner (1946-1968).
3. Puffin commuter (1960-2000).
4. Shearwater regional (1995-2040).
5. Ibis trimotor (1926-1945).
6. Pelican jumbo (1970-2010).
7. Swallow electric commuter (2035-).
8. Gannet jet (1958-1985), Skimmer (2046-), Bustard (1931-1950), Chough (1932-1955).

**The artists' merged orders** (agreed 2026-11-15):

- `art-trains`: (1) a colour pass on every existing train; (2) the 1935 and 1970 coaches rebuilt, and the
  intercity coach; (3) a parametric steam kit from the Kestrel's generator (about 4-5 h with its first engine, then
  1-1.5 h an engine): Dotterel and `tender_early_a`, then Lapwing, Dunlin and the four-wheel carriages, then Osprey
  and `tender_large_a`, then Bittern; (4) the diesel and electric kit rebuilt (Raven, Heron, Shrike, Curlew, Rook),
  then Jackdaw and Moorhen; (5) the units rebuilt, then Dipper, Starling, Grebe; (6) the high-speed sets and maglevs
  rebuilt, then Harrier; (7) the rest of the list above in its order.
- `art-road`: (1) the cargo bodies (1932 rigid with a rebuilt cab; 1972 and 2000 trailers; then 1905); (2-7) list
  items 1-6; (8) the three worst scenery cars (SUV, 1995 hatchback, pod); (9) Brackley, the bendy bus; (10) the
  horse-drawn set; (11) the electric lorry and bus; (12) the driverless set; (13) the charabanc; (14) the other cars.
- `art-ships`: (1) the motor barges rebuilt and their tankers; (2) the coaster rebuilt and its tanker; (3) the
  collier; (4) the river steamer; (5) the bulk coaster and product tanker; (6) the sailing barge, launch and
  hydrogen coaster rebuilt; (7) the water bus, container barge; (8) the hydrofoil; (9) the electric pair; (10) the
  ferry, packet and container feeder rebuilt. New hulls take 2-3 h, variants under an hour.
- `art-air`: (1) the livery system on the six; (2) Kite; (3) the 2042 airliner rebuilt; (4) Fulmar; (5) Puffin;
  (6) Shearwater; (7) the 1953 and 1934 rebuilt; (8) Ibis; (9) Pelican; (10) Swallow; (11) airports; (12) the rest.

**Only imported meshes in a build**: a row whose sidecar is on main but whose mesh the integrator has not yet
imported waits in `tools/content/fleet_hold.txt` (both generators skip it; a held variant puts its borrow back).
`tools/content/fleet_imported.py` checks the roster against the build checkout's `import_state.json`.

**How a body becomes a model**: `tools/content/fleet_rows.py` holds every new model's numbers and writes its row into
`content/vehicles.wbveh` (between `# ---- fleet ----` markers) once its sidecar is in `art/export/`, with the
length, bogies, axles and beam taken from the sidecar; `--list` says which models are in and which still wait.
Road vehicles go through `tools/content/road_roster.py`. Each batch: rows, `fleet_check.py`, the full `ctest`,
merge, and the integrator imports the meshes.

## 5. Borrows (to pay back)

A new model may only use an existing body that is honestly close, until its own arrives. Every
borrow is listed here and removed when paid back. Paid back: the Wren and the Valley coaches from 1850 (the
Lapwing, Dunlin and four-wheel carriages landed, 2026-11-15); every engine now has its own tender.

| Model | Borrows | Why it is honest enough | Until |
|---|---|---|---|
| Hobby, extended to 1960 | itself | closes the 1956-57 hole; streamliners ran into the 1960s | (permanent) |

## 6. Balance

### 6.1 Rules

- **Within a role and a year, no model dominates another** that is not in its last five years on sale:
  for any two, each must be better on at least one of speed, power (or capacity), price per unit of
  capacity, running cost per unit, reliability. A newer model may beat an old one on everything only
  once the old one is about to be withdrawn: that is the urge to replace.
- **Fast costs money**: within a role, price and running cost per seat (or tonne, or tractive kN)
  rise with speed, so a fast model pays on long routes (payment falls with time on board) and a slow
  one on short ones.
- **Specialists win at their job and lose elsewhere**: the heavy freight engine is cheapest per tonne
  on a hill and too slow for passengers; the railcar is cheapest for a branch and too small for a main
  line.
- **Temperament**: the newest and fastest of an era carry a lower `reliability` (860-900) than the
  plain workhorses (920-960).

`tools/content/fleet_check.py` checks the first rule for every role and year and prints the choices
per decade (section 1's table, from the data).

### 6.2 The autopilot and the tests

The balance test (`autopilot_meets_the_balance_targets`, 6 years on Marlvale) runs the fixed 1905
consist (Wren, Valley coaches, four-wheel wagons) by rail and picks the newest road vehicle, ship and
aircraft on sale; the decades runs pick the fastest engine for passengers and the strongest for
freight. New models change what it buys after their year; every change to the roster runs the full
`ctest` before it merges, and a re-blessed golden replay is said in the commit.

**A dry run of the whole roster** (every new model on a stand-in body, 2026-11-15): `fleet_check.py` finds
no model dominated; the balance test passes; the decades game from 1905 to 2050 on Marlvale runs through with the
new engines (Osprey and Bittern in 1910-20, Goshawk in the 1930s, Jackdaw and Fieldfare in the 1960s, Harrier and
Buzzard from 1976). The autopilot always buys the fastest engine for passengers and the strongest for freight, the
dearest of each era, so it ends 2050 with ¤1.57 m against ¤1.84 m with today's roster: a player who buys for value
does better. Its rule stays; it is a stress test, not a player.

### 6.3 New data keys (core content, `docs/core/api.md` 17.2)

- `duty <express|local|suburban|mixed|freight|trip|high_speed|maglev|coach|wagon|town_bus|coach_road|lorry|mail|passenger|freight_water|airliner>`: what the buy window filters on.
- `successor <vehicle id>`: what "Replace with" offers (instead of the newest engine on sale).
- `tender <vehicle id>`: the tender a steam engine takes (instead of the first tender on sale).
- `maker "<name>"`: shown in the buy window and the Gazette.

None of them changes the simulation, so the content hash and saved games are untouched.

## 7. What the buy windows need (sent to `interface`)

With three times the models, the window must stay a quick choice:

1. **Filter by duty** (express, local, freight, ...; for road: bus, coach, lorry, mail) as a row of
   chips, and **by what it carries** for wagons, lorries and ships. Default: the duties the player's
   line needs (a coal line shows freight engines and coal wagons).
2. **Only what is on sale** by default; a toggle shows **coming** (announced, with the year) and
   **withdrawn**.
3. **Group cargo rows by model**: one row per model with a cargo picker (all lorries and ships are one
   row per cargo today).
4. **Sort** by speed, power or capacity, price, running cost, reliability, year; remember the last.
5. **Compare**: pin two or three models side by side, with bars for speed, power or capacity, cost
   per year and reliability; and per row a small character tag ("fast, dear", "cheap to run").
6. **What is new**: a "new" mark for two game years after a model goes on sale; **about to go**: a
   mark from a year before `last year`.
7. **The tender** comes from the engine's `tender` key; "Replace with" from `successor`.
8. A **picture** of each model (the in-game mesh, turned slowly) rather than an icon.

## 8. The showcase games (night 4)

Six games on the 32 km region (seed 3), 1853, 1905, 1935, 1965, 1995 and 2030, each a running company with every mode
of its year, made by `tools/showcase/make.sh` on the build PC into `C:\ttd\showcase\` (`showcase_<year>.wbsave`,
`.json` for the new-game screen's Showcase row, `.jpg`); the integrator copies them into the package's
`content\showcase\`.

How one is made (`tools/showcase/showcase.cpp`): the region is generated three years before the year; the autopilot's
busy company builds for those three years on the Long pace (twelve economy months a calendar year, so the towns stay
as new as the region while the company gets 36 months of building): passenger lines, freight chains, buses and lorries,
ship and air lines, one passenger line wired when electric units are on sale. Then every model on sale that year that
the company has none of is bought onto a line of its mode (its own cargo first, else any line it can run on: a wagon
may run empty behind another line's engine), with airports of every size opened so every aircraft has a runway, and
ship lines for the missing ships' cargoes; a train that needs wires tries line after line until it runs. The pace is
set back to Normal, the bank to a healthy sum, ten minutes are played; anything that cannot reach its stops is taken
off; the JSON gets the opening view (the busiest station) and the places worth filming
(the working notes, `tools/showcase/places.py`).

The finals (2026-11-16; seven games, 2048 added for the space field): made from main with world's new
region, then build-core's `tools/showcase/extras.cpp` (a signalled main line between two big cities with passing loops,
an express and a mail train, in every year; a maglev in 2030; a sea port of two dredged harbours by Highmarsh with the
era's big ships), then this maker's fill and ten-minute check again (0 stuck, money rising). Models of the year on the
company's lines: 19/19 (1853), 28/28 (1905), 38/39 (1935), 50/50 (1965), 42/43 (1995), 35/35 (2030), 32/33 (2048);
missing the Wren tank in its last year, the Kittiwake and the Swift (no maglev route in 2048). Each ten-minute check plays 1.25 years at the
Normal pace, so the games ended in 1860, 1914, 1943, 1972, 2004, 2039 and 2059 (the JSON titles say so); a last pass
(`showcase --summer`) moved each to the end of July of its year, so none opens in winter. 25-51 lines, 26-44
trains, 38-70 road vehicles, 10-41 boats, 6-11 aircraft from 1935. Not there: through stations (the trunks end in
single-platform termini) and a junction station.
