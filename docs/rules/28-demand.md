# 28. Demand: places ask, trains bring (step 3d)

Our own rules, after the player's answers of 2026-12-07 (the notes of step 3d-demand): too little to decide; towns and works
ask for goods; goods must be carried to where they are needed; towns grow on what you bring; only stalls. Everything of
rules 16 to 27 holds unless this file says otherwise. **A design, not built yet**: the numbers below are the designer's
first set and will be moved by a pace model, as every age's were. Code to come: `core/src/demand.cpp`; numbers at the
top of `core/include/wb/chain.h` ("demand").

## One switch

The rules of this file hold on a map made with `MapOptions::demand` (needs `works`; the game's `world.demand`, on for
every new game). Without it a map, its hash and its rules are exactly M17's. The switch is in the save (the `DMD1`
block is there or it is not). An older save plays on as M17 did.

## The one rule of scarcity

**A good set down for an ask is paid from the stock, as building is.** The stock never goes below nothing, so an ask
takes only as much as the stock holds: what the stock cannot pay stays aboard and is set down on a later visit.

Everything else about the stock stays: a raw good counts when loaded, a made good when made; feeding a works never
changes the stock; building spends it; engines burn coal and diesel from it.

So every load of an asked good has one use: it stays in the stock to build with, or it goes to one ask. Feeding a
works stays free, so a chain is never a loss.

## What can be asked

| Good | Asked from | Never asked |
|---|---|---|
| Timber | the start | |
| Iron | Iron | |
| Bricks | Brick towns | |
| Steel | Steel | |
| Cement | Modern towns | |
| | | coal and diesel (fuel), logs, ore, clay, oil (raw), passengers |

Fuel is never asked, so an ask can never make an engine crawl.

## An ask

An ask belongs to one place (a town, a source or a works) and holds one good, an amount, what has come, and a gift.
It stays open until it is met. It never runs out, never shrinks, and nothing is lost when it is not served.

- **A station takes an asked good** when a place it reaches has an open ask for that good. For a town that is the
  station's town (`19`, the town with most houses in its reach); for a source or works, reach 3 as for feeding.
- A train unloads it up to what the ask still needs and what the stock holds. The rest stays aboard.
- **A works hands on what it makes** when that good can be asked now or a works takes it (rule 22 widened): the
  sawmill's timber from the first ask on.
- An ask is **met** when what has come reaches the amount. Its gift comes at once (below), `ChainEvent::AskMet`.
- A good set down for an ask counts in no works and makes nothing else. Feeding and asking at one station: a works'
  input is fed first, then asks.

## Towns ask

- **Every town a station of the company serves has one open ask.** So does the one town without a station nearest the
  middle of the company's stations: its ask is shown dimmed, as an invitation, and fills once a station serves it.
- **Room.** A town grows on passengers (rule 19, unchanged) only up to its **room**: the houses it had when the map was
  made, plus 4. **A town at its room with its ask not met stops growing** (`TownGrowth::waits_for_ask`;
  `ChainEvent::TownStalled` once). This is the only push back. Passengers still ride and count.
- **The gift: houses.** When its ask is met the town builds the gift's houses at once, three building sites at a time
  (20 seconds each, rule 19's places), and its room rises by the gift plus 4. The class landmarks come with the class,
  as now.
- **Its next ask** opens one game minute after a gift (the time the first sites stand).
- **Which good.** A town's asks alternate: every second ask is the newest good that can be asked; the others go through
  the older askable goods in turn, starting at a place fixed by the town's id, so neighbouring towns differ.
- **How much, and what it gives** (age 1; amounts × 1½ in age 2, × 2 in age 3; the gift stays):

  | The town's class | Timber, bricks, cement | Iron, steel | Gift |
  |---|---|---|---|
  | Hamlet (under 12 houses) | 60 | 30 | 4 houses |
  | Village (12) | 120 | 60 | 6 houses |
  | Town (32) | 200 | 100 | 8 houses |
  | City (70) | 300 | 150 | 10 houses |

- Coal set down in a town of a demand map goes to the store (rule 18) and gives no growth. Towns take nothing they
  do not ask for: an unasked good stays aboard (the train's trouble says so, rule 21).

## Sources and works ask (from the node Workshops)

- **One open ask of a source or works at a time in the first age, two from the second age on.**
- It goes to the served source or awake works that has not had its gift yet and lies nearest the middle of the
  company's stations (ties: the lower id). The next opens one game minute after one is met.
- **The gift: half as much again, for good.** A source digs a unit in two thirds of its time (20 a minute becomes 30;
  with Deep pits or Deep wells 30 becomes 45). A works makes three for every two it takes (its inputs per unit stay).
  Each place gets this gift once. Its model gains a second shed, stack or headframe; its chip carries a small stamp.
- **What each asks: a good from another chain, never its own input.**

  | Place | First age | Second age | Third age |
  |---|---|---|---|
  | Woodcutters' camp | timber, then iron | steel | cement |
  | Coal pit | timber | bricks | cement |
  | Ore mine | timber | bricks | cement |
  | Sawmill | iron | steel | steel |
  | Ironworks | timber | bricks | cement |
  | Clay pit | | iron | steel |
  | Brickworks | | timber | steel |
  | Steelworks | | bricks | cement |
  | Oil well, refinery | | | steel |
  | Cement works | | | steel |

  (The newest askable good of the list; "timber, then iron": iron once Iron is open.)
- **Amounts**: timber, bricks or cement 100 in the first age, 150 in the second, 200 in the third; iron or steel half.
- An ask of a source or works never stalls anything. A works without inputs stops, as now.

## Research counts asks

A new deed kind, **asks met**: how many asks (of towns and of works) have been met since the age began. It replaces
some of the deeds that only counted goods made, loaded or carried:

| Age | Node | Deeds before | Deeds with demand |
|---|---|---|---|
| 1 | Coal | 700 timber made; 2 camps served | **2 asks met**; 2 camps served |
| 1 | Town supplies, now **Workshops** | 500 passengers carried; 2 towns served | **3 asks met**; 2 towns served (opens: sources and works ask) |
| 1 | Bridges and tunnels | 1,200 timber made; 3 stations | **4 asks met**; 3 stations |
| 1 | Iron | 450 coal loaded; 4 trains | **6 asks met**; 4 trains |
| 1 | Founding | 200 iron made; 6 trains | **8 asks met**; 6 trains |
| 1 | The next age | 400 iron made; a served city; all open | **12 asks met**; a served city; all open |
| 2 | Steel | 600 bricks made; 2 clay pits served | **3 asks met**; 2 clay pits served |
| 2 | Viaducts | 1,500 bricks made; 12 stations | **6 asks met**; 12 stations |
| 2 | Steel wagons | 450 steel made; 5 towns served | **9 asks met**; 5 towns served |
| 2 | The third age | 2,200 steel made; 2 served cities; all open | **14 asks met**; 2 served cities; all open |
| 3 | Cement | 300 diesel made; 2 oil wells served | **3 asks met**; 2 oil wells served |
| 3 | Heavy diesel | 2,000 diesel made; 3 oil wells served | **6 asks met**; 3 oil wells served |
| 3 | Concrete viaducts | 1,500 cement made; 15 stations | **9 asks met**; 15 stations |
| 3 | The fourth age | 10,000 diesel made; 3 served cities; all open | **16 asks met**; 3 served cities; all open |

Every other node keeps its deeds. The first node of each age keeps its own (Signalling, Brick towns, Diesel engines),
so the first line of a game and the first minutes of an age play as now. Town sizes (a served village, town, city)
now grow only with met asks, so they ask for decisions too.

No dead ends (rule 17): an ask only asks for a good the company can make now (its node open, a source of it on the
map); a deed never asks for more asks than can open.

## Stalls, all of them

| What | When | Shown |
|---|---|---|
| A town stops growing | it is at its room and its ask is not met | its ask's ticket gets the red edge; the log once |
| A train keeps an asked good aboard | the stock holds less than it brings | the log once: "Lindach took 10 timber: the stock had no more" |
| A train keeps an unasked good aboard | no place on its route asks for it now | the train's trouble (rule 21), with the open asks for that good as the cure |
| A works stops | an input is empty | as now |

## Events and views

`ChainEvent::AskOpened`, `AskMet`, `TownStalled`, `AskShort` (the stock could not pay). `asks(sim)`: every open ask
(place, kind, good, amount, come, gift, dimmed, the trains whose orders bring it). `TownGrowth::room`,
`waits_for_ask`. `WorksView::gifted`. `next_step` learns `ServeAsk` (the nearest open ask a train could reach).

## Saving

A `DMD1` block, written only on a demand map: its version; per town its room, its ask (good, amount, come) and the
count of asks it has had; the open asks of sources and works; which places have their gift; the asks met since the
game began and the count at each turn. `kSaveFormat` grows by one. A save without `DMD1` plays as M17.
