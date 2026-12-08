// Step 3d: demand. Towns ask for goods; a load brought to an ask is paid from the company's stock, so every load of an
// asked good has one use: building, or one town's growth. A town grows on passengers up to its room; at its room with
// its ask unmet it waits (the one stall). Research counts asks met.
// The rule: docs/rules/28-demand.md. The contract with the game: this header and the 3d additions in chain.h (events,
// DeedKind::AsksMet), age.h (StripChip::owed, TownGrowth::room, StepKind::ServeAsk, SaveInfo::demand) and sim.h
// (MapOptions::demand); the notes of step 3d.
//
// Only on a map made with MapOptions::demand (needs works). Without it nothing here asks, and a map, its hash and its
// rules are exactly M17's. In a sandbox nothing asks.
#pragma once
#include <cstdint>
#include <vector>

#include "wb/chain.h"
#include "wb/types.h"

namespace wb {

class Sim;

// ---- the numbers (docs/rules/28-demand.md quotes them; the pace model moved them, see the notes of step 3d) --

// What a town asks by its class when the ask opens (TownSize order: hamlet, village, town, city), in the first age.
// "Bulk": timber, bricks, cement. "Fine": iron, steel. The gift: houses built when it is met.
constexpr int32_t kAskBulk[4] = {60, 120, 200, 300};
constexpr int32_t kAskFine[4] = {30, 60, 100, 150};
constexpr int32_t kAskGift[4] = {4, 6, 8, 10};
// Later ages ask more (trains are longer): amount x kAskAgeMul[age - 1] / 2; the gift stays.
constexpr int32_t kAskAgeMul[3] = {2, 3, 4};
constexpr uint32_t kRoomExtra = 4;      // a town's room: its houses when the map was made + 4; a gift raises it by gift + 4
constexpr int32_t kAskNextTicks = 1800; // a town's next ask opens a game minute after its last was met
constexpr int32_t kGiftSiteTicks = 200; // a gift house's building site: a third of a house's (as three at a time)
// research on a demand map: asks met since the age began, in place of the first age's "made" deeds (rule 28)
constexpr int64_t kDeedCoalAsks = 2;
constexpr int64_t kDeedSuppliesAsks = 3;
constexpr int64_t kDeedBridgesAsks = 4;
constexpr int64_t kDeedIronAsks = 6;
constexpr int64_t kDeedFoundingAsks = 8;
constexpr int64_t kDeedGateAsks = 10;
// s3d-core-c: a new station whose reach holds a works or a source and fewer houses than this is named after the works
// ("<nearest town> <Kind>", docs/rules/28-demand.md, "Station names")
constexpr int kWorksNameHouses = 3;

// ---- reading ----

bool demand_map(const Sim& sim);  // the map was made with MapOptions::demand (also true for its saves)

struct AskView {
  uint32_t town = 0;         // the town that asks
  TileXY centre;             // its centre (where the ticket hangs)
  Good good = Good::Timber;  // timber; iron from the node Iron; later ages bricks, steel, cement
  int32_t amount = 0;        // how much it asks
  int32_t come = 0;          // how much has come (0..amount)
  int32_t gift = 0;          // houses it builds when met
  bool invitation = false;   // no station serves the town yet: draw the ticket dimmed
  bool waits = false;        // the town is at its room and waits for this ask: the red edge
  uint32_t number = 1;       // the town's how-manyth ask (1: its first)
  uint64_t opened_tick = 0;  // tick + 1 it opened
  // s3d-core-b: the town has no plot or street left for its next gift: this ask stays open and is met as usual (its
  // houses are built when there is room), but no ask opens after it until the town is free (TownGrowth::hemmed_in)
  bool hemmed_in = false;
  std::vector<uint32_t> stations;  // stations that serve the town (a station takes the asked good for it), by id
  std::vector<uint32_t> trains;    // trains whose orders stop at one of them and that have a wagon for the good, by id
};
// The open asks shown now: every served town's (by town id), then the invitation (at most one).
std::vector<AskView> asks(const Sim& sim);
bool town_ask(const Sim& sim, uint32_t town, AskView& out);  // false: no ask of this town is shown now
// The goods an ask may name now, oldest first (never one the company cannot make yet: its node open, its works on the
// map). Empty before the first timber is made, off a demand map and in a sandbox.
std::vector<Good> askable_goods(const Sim& sim);
int64_t asks_met(const Sim& sim);           // since the game began
int64_t asks_met_this_age(const Sim& sim);  // since the present age began (what DeedKind::AsksMet counts)
// Bumped whenever anything an AskView shows may have changed (an ask opened, goods came, met, a town stalled, a
// station came or went).
uint64_t demand_revision(const Sim& sim);

}  // namespace wb
