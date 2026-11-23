# 21. Trains that cannot do their job, and the first chain led by the hand

Written 2026-11-23 evening (helper `first`, branch `n5-first`) after the player's first game of the age: two camp
stations, a tank engine with four log wagons between them, no sawmill; 80 logs aboard for ever, 0 timber, nothing on
screen said why. **No rule of play changes here.** The core already holds everything; the game reads one more field
through the facade (`wbg::VehicleLoad::from`, the core's `wb::VehicleLoad::from`: the station a wagon's load was taken
on at, which rule 16 never unloads it at). Saves are untouched. Everything below is what the interface shows.

## A train's trouble (`FWbTrainTrouble`, `game/Source/Waybill/Private/WbChainFirst.cpp`)

Every train with an engine, every frame, in this order (the first that holds):

1. **No route** (`NoRoute`): fewer than two different stations in its orders.
2. **Goods that go nowhere** (`StuckGoods`): a good aboard with no station of its orders, other than the one it was
   taken on at, that takes it (passengers: a station of another town). Then the same for every good the train would
   load on its route (a station of its orders gives it and a wagon carries it): no other station of its orders takes
   it. Only when some works that may be placed now takes the good (no alert where there is no cure yet: coal before
   the ironworks opens).
3. **Nothing to carry** (`NothingToCarry`): nothing aboard, and no station of its orders gives a good any of its
   wagons carries, while some station gives a good a wagon of this age carries (coaches between two camps; an engine
   with no wagons).

A trouble is **told** (`bShown`) once it has held `first.trouble_after_s` (4) seconds and the train is out of its
depot: an icon in the tray (top right, the good's picture with the red mark) that stays while the trouble lasts and
leaves when it is cured; a round mark over the engine in the world; the same mark on the train's card. A click on any
of them leads to the cure.

## The cure

- **Goods that go nowhere**: the works that takes the good (the sawmill for logs), beside a station of the train's
  orders other than where its goods came from (nothing aboard: other than where it heads now), one that does not give
  the good itself first, the nearest to the engine. A ghost of the works stands there (found with the core's `test`:
  within reach of that station, two tiles clear of its platforms, never near a source); the Works tool comes into hand
  with that kind, the camera goes there; one click on the ghost builds it (the Works tool's own command, free like
  every sawmill). Placed anywhere else by hand, it cures as well.
- **Nothing to carry**: out of the depot, the train's card with "to the depot" glowing; in the depot, the depot's buy
  tray with the right wagon glowing (wagons are free), then "start".
- **No route**: the train's card with "add stop" glowing, the stations to pick ringed.

Two camps' stations both give logs, so one sawmill by one of them cures the logs from the other only: the logs taken
on beside the new sawmill go nowhere in turn, and the train says so again with the second sawmill as its cure. Each
step is free, so the player is never stuck (rule 16: track, stations' first eight tiles, depots, wagons, the sawmill
and the first engine while the company has none are free).

## The first chain (`FWbGuide::bFirst`, `Links`, `Present`)

Until timber has been made in this game (a sawmill's count, kept in the save) or is in the stock, the goal card shows
the chain as six pictures: camp, station, the log train, station, sawmill, timber. A link that stands is ticked; the
log train is ticked only when its orders run from a station that gives logs to one that takes them, it has a way and
it runs; it carries the red mark while it stands and cannot do its part. The present step, whatever was built first:

1. a station by a camp (the station button, the camp ringed);
2. a train in trouble: its cure (above);
3. the sawmill (the Works button and the sawmill's tile; the ghost beside a station of the log train's route that
   does not give logs, or, with no train yet, 9 to 16 tiles from the camp's station, clear of every source);
4. a station by the sawmill; a depot; an engine (the depot ringed, "new vehicle" and the engine glowing); log wagons
   for an engine without them; its orders; track when it finds no way; "start" when it stands stopped;
5. then nothing to do but wait: the timber link is the present one.

The step never goes quiet while the first chain is led or while a train cannot do its job (`guide.quiet_after_s`
applies after). The next button carries a steady teal ring and a small chevron over its breath. "Go there" at the
row's end moves the camera to the present step's place.
