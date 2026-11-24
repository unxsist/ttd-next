# 22. Works with two inputs, and works that feed works (step 3)

Our own rules, after the notes of step 3-second-age. The first age's ironworks already takes two goods
(`20-the-first-age.md`); this file states the rule for every works with more than one input, and adds what is new in
the second age: **a good made at one works rides by train to another works**. Nothing here changes the first age's
numbers. The stock is credit (`16-goods-and-stock.md`): carrying goods and setting them down never changes it.

## A works with two inputs

- A works kind lists what it takes per unit (`WorksKindInfo::takes`): one or two goods, one of each per unit in this
  step (the ironworks: iron ore and coal; the steelworks: iron and coal).
- Each input has its own pile at the works, filled by goods set down at a station that reaches it, without a cap
  (drawn full at `kInputPileShown`).
- **It makes a unit only while every input pile holds what one unit takes.** It takes them all at the start of the
  unit's time, as the ironworks does now. A unit under way when an input runs dry is finished.
- **Half fed**: with one pile empty the works stands still; what the other pile holds waits, untouched and unlost,
  however long. Its stall is `LacksInput` and `WorksView::lacks` names the empty input (with both empty: `NoInput`;
  with no station in reach: `NoStation`, before either).
- **Unequal feeding**: the fuller pile grows while the works makes at the rate of the scarcer good. Nothing is wasted;
  the works never takes more of one good than of the other.
- `WorksView::lacks` is the first empty input in the kind's order; `WorksView::inputs` (new) lists every input with
  its pile and whether a good of it was set down in the last 10 seconds (`kInputRecentTicks` 300), so the chip can
  draw each well, and draw an input red only when its pile is empty.

## A train brings a good

- A train unloads a good at a station when some works in that station's reach takes it (the nearest such works,
  ties the lower id), as now. Coal also unloads anywhere (`18-fuel.md`).
- **The wrong good**: a train that stops with a good no works in reach takes (clay at a steelworks' station) keeps it
  aboard. It is not lost; the train's trouble says so (`21-trains-that-cannot-work.md`: goods that go nowhere, with
  the works that takes it as the cure).
- Two works in one station's reach that take the same good: the nearest gets it all (as now). The player places a
  second station to feed both.
- Setting down a good at a works never changes the stock, whatever the good: it was counted when it was loaded
  (raw) or made (made goods).

## A works that feeds a works (new)

- **A works hands on what it makes when a works kind that takes that good is open to the player** (has been
  unlocked by research), not only placed. The sawmill's timber when towns want it (as now); the ironworks' iron once
  the Steel node is open.
- It shares what it makes among every station that reaches it, one each in turn, as far as each has room (160 of a
  good, `kStationWaitCap`), as the sawmill does now. What does not fit stays in its yard pile (cap 60, then it keeps
  making: the stock is credit and the yard is only drawn).
- A good handed on was counted in the stock when it was made. Loading it onto a train counts nothing again; setting it
  down at the next works changes nothing; the next works' own good counts when made.
- **Nothing is unloaded where it was loaded** (as now): a station that reaches both an ironworks and a steelworks
  hands the iron to trains but never feeds the steelworks with it. Every works is fed by train.
- The flat wagon carries iron (20; 30 with Steel wagons).

## Edge cases

| Case | What happens |
|---|---|
| Steelworks placed before any iron rides | `LacksInput` (iron) or `NoInput`; its chip shows both wells empty, iron first |
| Iron arrives, coal does not | iron piles up; nothing made; the coal well red after 10 s, the iron well ticked |
| A works removed with goods in its input piles | they go with it (undo brings them back), as the sawmill's logs do |
| An ironworks with no station in reach after Steel | its iron stays in its yard (cap 60 drawn), still counted in the stock |
| A save from before Steel | the ironworks hands nothing on; from the tick Steel opens it starts sharing its next iron (its yard pile is not dumped onto the platform) |
| Sandbox | every works takes and hands on as in a game; nothing is locked |

## What the game reads

`WorksView::inputs` (new: good, pile, recent), `lacks`, `stall`; `StationGoods` for iron waiting at an ironworks'
station; the trouble of a train (`21`). Code: `core/src/chain.cpp`; numbers in `chain.h`.
