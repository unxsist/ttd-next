// Step 2a: the first chain. Goods and the company stock, sources and works with their piles, a station's reach, goods
// waiting at stations, what each wagon holds, the full-load flag, costs in goods (what is free, what is missing),
// research nodes with their deeds, locks, and sandbox.
// The rules: docs/rules/16-goods-and-stock.md and 17-research.md. The contract with the game: this header (changes
// after its first publication are listed in the notes of step 2a).
//
// No money: one shared stock of goods pays for building. The basics are free. The stock is credit: spending it takes
// no goods off the map. Raw goods count in the stock when a train loads them; made goods when a works makes them.
// A map made with MapOptions::camps starts as a game (sandbox off); any other map, and every save from before 2a,
// is a sandbox (everything open and free), so the older scripts and saves run as they did.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "wb/types.h"

namespace wb {

class Sim;

// ---- the numbers: one table for the whole slice (change them here; docs/rules/16 and 17 quote them) ----
// Times are in ticks (30 a second at normal speed). Modelled pace on seed 1 (core/tests/scripts/chain-pace.txt):
// see the notes of step 2a.

// sources and works
constexpr int32_t kCampTicksPerLog = 90;     // a camp cuts a log every 3 seconds (20 a minute)
constexpr int32_t kCampPile = 60;            // its pile holds 60 logs (a new map starts with it full)
constexpr int32_t kSawTicksPerTimber = 20;   // a sawmill saws a log into timber every 2/3 second (90 a minute, fed)
constexpr int32_t kSawPile = 60;             // the timber shown in its yard
// stations and wagons
constexpr int kReach = 3;                    // a station reaches a works when a platform tile lies within 3 tiles of it
constexpr int kStationWaitCap = 160;         // goods of one kind waiting at a station (more stays at the source)
constexpr int32_t kWagonCapacity = 20;       // a log wagon's logs, an open wagon's timber
constexpr int32_t kLoadStepTicks = 15;       // loading and unloading go in steps this far apart (half a second)
constexpr int32_t kLoadPerStep = 5;          // each wagon moves up to this much a step
// costs in timber (the basics are free)
constexpr int64_t kFreeStationTiles = 8;     // a station's first eight platform tiles are free
constexpr int64_t kCostStationTile = 10;     // timber per platform tile beyond the free ones
constexpr int32_t kShortBridge = 4;          // bridges of up to 4 tiles head to head are open from the start
constexpr int64_t kCostBridgeSpan = 30;      // timber per tile between a short bridge's heads
constexpr int64_t kCostLongBridgeSpan = 100; // timber per tile between a long bridge's heads (saved for)
constexpr int64_t kCostTunnelTile = 120;     // timber per tunnel tile, mouths included (saved for)
constexpr int64_t kCostSignal = 5;           // timber per new signal (changing one is free)
constexpr int64_t kCostTankEngine = 120;     // timber (free while the company has no engine)
constexpr int64_t kCostTenderEngine = 300;   // timber
// research deeds
constexpr int64_t kDeedSignallingTimber = 240;   // Signalling: timber made since the game began ...
constexpr int64_t kDeedSignallingTrains = 2;     // ... and trains owned (DeedKind::TrainsOwned)
constexpr int64_t kDeedEngineTimber = 700;       // A stronger engine: timber made since the game began ...
constexpr int64_t kDeedEngineTowns = 2;          // ... and towns linked
constexpr int64_t kDeedBridgesTimber = 1550;     // Bridges and tunnels: timber made since the game began ...
constexpr int64_t kDeedBridgesStations = 3;      // ... and stations
constexpr int kTownLinkReach = 5;                // a town counts as linked through a station this close to its centre

// ---- the numbers of the first age (step 2b; docs/rules/18-fuel.md, 19-passengers-and-towns.md, 20-the-first-age.md) ----
// They apply on a map made with MapOptions::mines. Modelled pace on seed 1 (core/tests/scripts/age-pace.txt): see
// the notes of step 2b. Values may still be retuned for the pace: read them from here, do not copy them.

// sources and works
constexpr int32_t kPitTicksPerCoal = 90;      // a coal pit digs a coal every 3 seconds (20 a minute), once awake
constexpr int32_t kPitPile = 60;              // its pile (full when it wakes)
constexpr int32_t kMineTicksPerOre = 90;      // an ore mine digs an ore every 3 seconds (20 a minute), once awake
constexpr int32_t kMinePile = 60;
constexpr int32_t kIronTicksPerIron = 45;     // an ironworks smelts one ore and one coal into one iron every 1.5 seconds
                                              // (40 a minute while it has both: two mines' and two pits' worth)
constexpr int32_t kIronPile = 60;             // the iron shown in its yard
constexpr int32_t kInputPileShown = 120;      // a works' input pile is drawn full at this many (it takes any amount)
// fuel (the tank engine burns nothing, ever)
// round 3: an engine in steam burns by time: out of its depot and not stopped by the player, running or waiting
constexpr int32_t kFuelTenderPerMinute = 7;    // coal a tender engine in steam burns a game minute, alone
constexpr int32_t kFuelGoodsPerMinute = 12;    // coal a goods engine in steam burns a game minute, alone
constexpr int32_t kFuelWagonsPerCoal = 2;      // one more coal a minute for every two wagons behind a burning engine
// (the three below are no longer used: burning by distance was replaced; kept so older code compiles)
constexpr int32_t kFuelTenderPer100Tiles = 16;
constexpr int32_t kFuelGoodsPer100Tiles = 22;
constexpr int32_t kFuelWagonPer100Tiles = 2;
constexpr int32_t kCrawlPercent = 30;         // out of coal: this share of its top speed
constexpr int32_t kCoalLowMinutes = 5;        // the coal chip warns when the engines in steam have less than five
                                              // game minutes of coal left
constexpr int64_t kCoalLowPerEngine = 30;     // (no longer used: the warning is in minutes left)
// passengers
constexpr int32_t kCoachSeats = 30;           // passengers in a coach
constexpr int32_t kPassengerTicksPerHouse = 1200;  // each house in a station's reach sends one passenger every 40 seconds
constexpr int kPassengerWaitCap = 160;        // passengers waiting at a station (more stay at home)
// towns
constexpr uint32_t kVillageHouses = 12;       // a town's class by its houses: a village from 12 ...
constexpr uint32_t kTownHouses = 32;          // ... a town from 32 ...
constexpr uint32_t kCityHouses = 70;          // ... a city from 70 (a class never falls)
constexpr int32_t kGrowthPerPassenger = 1;    // growth points for each passenger set down, to the town left and the town reached
constexpr int32_t kGrowthPerTimber = 3;       // growth points per timber delivered to a town that wants it
constexpr int32_t kGrowthPerCoal = 2;         // growth points per coal delivered to a town that wants it
constexpr bool kTownsUseTimber = true;        // timber set down in a town is spent: it leaves the stock, as building
                                              // does (never below nothing). Coal never does (rules 18, 19)
constexpr int32_t kHousePointsBase = 40;      // a new house needs this many points ...
constexpr int32_t kHousePointsPerHouse = 1;   // ... plus this many per house the town already has
constexpr int32_t kSiteTicks = 600;           // a building site stands 20 seconds, then the house does
constexpr int kTownReach = 16;                // a town builds no further than this from its centre
constexpr int32_t kRebuildShare = 3;          // rebuilding a house larger costs a third of a new house's points
constexpr int32_t kRecentTicks = 9000;        // "recent" in the views: the last five game minutes
// costs and locks of the age (timber as before; iron for the big things)
constexpr int64_t kStationTilesStart = 10;    // a station of up to 10 platform tiles is open from the start
constexpr int64_t kStationTilesBig = 32;      // up to 32 with Unlock::BigStations; more with Unlock::GrandStations
constexpr int64_t kCostGrandStationTile = 5;  // iron per platform tile beyond kStationTilesBig
constexpr int32_t kLongBridgeMax = 10;        // a bridge longer than 10 tiles head to head is an iron bridge
constexpr int64_t kCostIronBridgeSpan = 20;   // iron per tile between an iron bridge's heads
constexpr int64_t kCostGoodsEngine = 300;     // iron (round 2: was 200)
constexpr int64_t kCostTenderEngineAge = 400; // timber for a tender engine on an age map (step 2a's maps: 300)
constexpr int64_t kCostIronworks = 400;       // timber for an ironworks (the sawmill stays free)
constexpr int kWagonsStart = 6;               // a train of more than six wagons needs Unlock::LongTrains
// research deeds of the age (Signalling and Bridges and tunnels keep the amounts above)
// The morning of 2026-11-23: every amount after Coal was cut (the playtest waited 150 of its 162 minutes; the model's
// gate comes from about three hours to about an hour and a half, rule 20 "The pace"). Before: Bridges 2,300, the
// engine's coal 300, passengers 2,600 and 800, Iron's coal 1,500, iron 250, 750 and 1,400; a house 60 points plus 3.
constexpr int64_t kDeedBridgesTimberAge = 1200;   // Bridges and tunnels on an age map: timber made (step 2a: 1,550)
constexpr int64_t kDeedCoalTimber = 700;          // Coal: timber made ...
constexpr int64_t kDeedCoalCamps = 2;             // ... and camps served
constexpr int64_t kDeedEngineCoal = 150;          // A stronger engine (on an age map): coal loaded ... (and kDeedEngineTowns)
constexpr int64_t kDeedPassengerCarried = 1400;    // Passenger service: passengers carried ...
constexpr int64_t kDeedPassengerHouses = 12;      // ... and a served town of this many houses (a village)
constexpr int64_t kDeedSuppliesCarried = 500;    // Town supplies: passengers carried ...
constexpr int64_t kDeedSuppliesTowns = 2;         // ... and towns served
constexpr int64_t kDeedIronCoal = 450;           // Iron: coal loaded ...
constexpr int64_t kDeedIronTrains = 4;            // ... and trains owned
constexpr int64_t kDeedGoodsIron = 120;           // A goods engine: iron made ...
constexpr int64_t kDeedGoodsHouses = 32;          // ... and a served town of this many houses (a town)
constexpr int64_t kDeedGrandIron = 300;          // Iron bridges and big stations: iron made ...
constexpr int64_t kDeedGrandStations = 5;         // ... and stations
constexpr int64_t kDeedGateIron = 400;           // The next age: iron made, a served city (kCityHouses), every other node open

// ---- the numbers of the second age (step 3; docs/rules/22-works-that-feed-works.md, 23-the-step-into-an-age.md,
// 24-the-second-age.md) ----
// They apply on a map made with MapOptions::mines once its first age has turned (age_number() 2). Modelled pace on
// four seeds (core/tests/scripts/age2-pace.txt): see the notes of step 3. Read them from here.

// sources and works
constexpr int32_t kClayTicksPerClay = 90;     // a clay pit digs a clay every 3 seconds (20 a minute)
constexpr int32_t kClayPile = 60;             // its pile (full when the turn places it)
constexpr int32_t kBrickTicksPerBrick = 30;   // a brickworks fires a brick of one clay every second (60 a minute: three pits)
constexpr int32_t kBrickPile = 60;            // the bricks shown in its yard
constexpr int32_t kSteelTicksPerSteel = 60;   // a steelworks makes a steel of one iron and one coal every 2 seconds
constexpr int32_t kSteelPile = 60;            // the steel shown in its yard
constexpr int32_t kInputRecentTicks = 300;    // an input "has come lately" (WorksView::inputs): set down in the last 10 s
constexpr int32_t kDeepPitTicksPerCoal = 60;  // Deep pits: every coal pit digs a coal every 2 seconds (30 a minute)
// costs
constexpr int64_t kCostSteelworks = 300;      // bricks
constexpr int64_t kCostViaductSpan = 12;      // bricks per tile between a viaduct's heads, any length
constexpr int32_t kViaductMin = 3;            // a viaduct's length head to head ...
constexpr int32_t kViaductMax = 64;           // ... (the girder bridge's longest)
constexpr int64_t kCostExpressEngine = 200;   // steel
constexpr int64_t kCostHeavyEngine = 300;     // steel
// fuel (coal a game minute in steam, plus one for every kFuelWagonsPerCoal wagons; tenders are not wagons)
constexpr int32_t kFuelExpressPerMinute = 9;
constexpr int32_t kFuelHeavyPerMinute = 15;
// wagons and trains
constexpr int32_t kWagonCapacitySteel = 30;   // every goods wagon with Steel wagons (coaches stay kCoachSeats)
constexpr int kWagonsLong = 22;               // wagons a train may have with Long trains (an engine, its tender, 22)
// towns
constexpr int32_t kGrowthPerBrick = 4;        // growth points per brick set down in a town that wants it (spent)
// the clay pits the turn places (24, "Clay pits on the map")
constexpr int kClayPitsMin = 4, kClayPitsMax = 6;  // on a 128 x 128 map (in proportion elsewhere, at least one)
constexpr int kClayWaterNear = 3, kClayWaterFar = 8;  // tiles to the nearest river or lake
constexpr int kClayClearTrack = 3;            // no track, station or depot this near (2 when places are few)
constexpr int kClayClearTown = 4;             // no road or house this near
constexpr int kClaySpacing = 12;              // tiles from every other source
// research deeds of the second age (amounts count from the turn)
constexpr int64_t kDeedBrickTownsBricks = 250;   // Brick towns: bricks made ...
constexpr int64_t kDeedBrickTownsTowns = 3;      // ... and towns served
constexpr int64_t kDeedSteelBricks = 600;        // Steel: bricks made ...
constexpr int64_t kDeedSteelPits = 2;            // ... and clay pits served
constexpr int64_t kDeedDeepCoal = 1800;          // Deep pits: coal loaded ...
constexpr int64_t kDeedDeepTrains = 10;          // ... and trains owned
constexpr int64_t kDeedViaductBricks = 1500;     // Viaducts: bricks made ...
constexpr int64_t kDeedViaductStations = 12;     // ... and stations
constexpr int64_t kDeedExpressPassengers = 2000; // Express engine: passengers carried ...
constexpr int64_t kDeedExpressSteel = 250;       // ... and steel made
constexpr int64_t kDeedHeavySteel = 350;         // Heavy goods engine: steel made ...
constexpr int64_t kDeedHeavyPits = 3;            // ... and coal pits served
constexpr int64_t kDeedWagonsSteel = 450;        // Steel wagons: steel made ...
constexpr int64_t kDeedWagonsTowns = 5;          // ... and towns served (was "linked": separate lines never join
                                                 // five towns in one network; served asks for the same five lines)
constexpr int64_t kDeedLongSteel = 900;         // Long trains: steel made ...
constexpr int64_t kDeedLongMines = 2;            // ... and ore mines served
constexpr int64_t kDeedGate2Steel = 2200;        // The third age: steel made ...
constexpr int64_t kDeedGate2Cities = 2;          // ... served cities (kCityHouses), and every node above open

// ---- works on the map (step 3b; docs/rules/25-works-on-the-map.md): a map made with MapOptions::works ----
// how many on a 128 x 128 map (in proportion to the area elsewhere, at least one of each)
constexpr int kMapSawmills = 3;               // the map maker
constexpr int kMapIronworks = 2;
constexpr int kMapBrickworks = 2;             // the turn into the second age
constexpr int kMapSteelworks = 2;
// where (tiles, the larger of x and y, footprint to footprint)
constexpr int kWorksInputGap = 8;             // at least this far from every source of a good it takes
constexpr int kWorksInputReach = 24;          // its nearest source of each input at most this far (dropped if none)
constexpr int kWorksInputBest = 14;           // the distance to an input the pass likes best
constexpr int kWorksSpacing = 6;              // at least this far from every other source and works
constexpr int kWorksApart = 20;               // a works at least this far from every other of its kind
constexpr int kWorksTownClear = 2;            // no road or house within this many tiles
constexpr int kWorksTownNear = 6;             // ... and a road or house within this many scores best
constexpr int kWorksHamletClear = 6;          // no house or road of a hamlet within this many (room for its station)
constexpr int kWorksTrackClear = 2;           // the turn: no track, station or depot within this many tiles
constexpr int kStartSawmillMin = 10;          // the start sawmill: this many to ...
constexpr int kStartSawmillMax = 18;          // ... this many tiles from the start camp, over easy land
// Founding (node 22): its deeds, and what founding a works costs (free while none of its kind stands)
constexpr int64_t kDeedFoundingIron = 200;    // iron made ...
constexpr int64_t kDeedFoundingTrains = 6;    // ... and trains owned
constexpr int64_t kCostFoundSawmill = 400;    // timber (a tender engine)
constexpr int64_t kCostFoundIronworks = 400;  // timber
constexpr int64_t kCostFoundBrickworks = 400; // timber: the first brickworks never waits for bricks
constexpr int64_t kCostFoundSteelworks = 300; // bricks (as kCostSteelworks)

// ---- the numbers of the third age (step 4a; docs/rules/26-the-third-age.md, 27-diesel.md) ----
constexpr int32_t kOilTicksPerOil = 90;       // an oil well pumps an oil every 3 seconds (20 a minute)
constexpr int32_t kOilPile = 60;
constexpr int32_t kDeepWellTicksPerOil = 60;  // Deep wells: 30 a minute
constexpr int32_t kDieselTicksPerDiesel = 30; // a refinery makes a diesel of one oil every second (60 a minute)
constexpr int32_t kDieselPile = 60;
constexpr int32_t kCementTicksPerCement = 45; // a cement works makes a cement of one clay and one coal every 1.5 s
constexpr int32_t kCementPile = 60;
constexpr int64_t kCostWagtail = 100;         // steel
constexpr int64_t kCostSwift = 250;           // steel
constexpr int64_t kCostGodwit = 350;          // steel
constexpr int32_t kFuelWagtailPerMinute = 4;  // diesel a game minute in service (+1 per two wagons)
constexpr int32_t kFuelSwiftPerMinute = 8;
constexpr int32_t kFuelGodwitPerMinute = 12;
constexpr int64_t kCostConcreteSpan = 6;      // cement per tile between a concrete viaduct's heads, any length
constexpr int32_t kWagonCapacityBogie = 40;   // every goods wagon with Bogie wagons (coaches stay kCoachSeats)
constexpr int32_t kGrowthPerCement = 5;       // growth points per cement set down in a town that wants it (spent)
constexpr int32_t kFlatsHouses = 50;          // a town of this many houses builds flats (with Modern towns)
constexpr int32_t kFlatsShare = 5;            // flats are at most one in this many of a town's houses of the third age
constexpr int32_t kFlatsRingPct = 40;         // ... and only in its outer ring: this share of them, farthest from the centre
constexpr int64_t kCostFoundRefinery = 300;   // steel (founding, rule 25)
constexpr int64_t kCostFoundCementWorks = 400;// bricks
// the turn's pass (rule 26), on a 128 x 128 map (in proportion elsewhere, at least one)
constexpr int kOilWellsMin = 4, kOilWellsMax = 6;
constexpr int kMapRefineries = 2;
constexpr int kMapCementWorks = 2;
constexpr int kOilTownFar = 20;               // a well likes to be this far from the nearest town centre
// research deeds of the third age (amounts since its turn)
constexpr int64_t kDeedDieselEnginesDiesel = 150;  // Diesel engines: diesel made ...
constexpr int64_t kDeedDieselEnginesRunning = 6;   // ... and trains running
constexpr int64_t kDeedCementDiesel = 450;         // Cement: diesel made ...
constexpr int64_t kDeedCementWells = 2;            // ... and oil wells served
constexpr int64_t kDeedDeepWellsOil = 2000;        // Deep wells: oil loaded ...
constexpr int64_t kDeedDeepWellsTrains = 12;       // ... and trains owned
constexpr int64_t kDeedModernCement = 300;         // Modern towns: cement made ...
constexpr int64_t kDeedModernHouses = 90;          // ... and a served town of this many houses
constexpr int64_t kDeedMainlinePassengers = 2500;  // Mainline diesel: passengers carried ...
constexpr int64_t kDeedMainlineDiesel = 2200;      // ... and diesel made
constexpr int64_t kDeedHeavyDiesel = 3000;         // Heavy diesel: diesel made ...
constexpr int64_t kDeedHeavyWells = 3;             // ... and oil wells served
constexpr int64_t kDeedConcreteCement = 700;      // Concrete viaducts: cement made ...
constexpr int64_t kDeedConcreteStations = 15;      // ... and stations
constexpr int64_t kDeedBogieCement = 1000;         // Bogie wagons: cement made ...
constexpr int64_t kDeedBogieTowns = 6;             // ... and towns served
constexpr int64_t kDeedGate3Diesel = 10000;        // The fourth age: diesel made ...
constexpr int64_t kDeedGate3Cities = 2;            // ... served cities, and every node above open

// ---- goods ----

// Every good the game knows. Ids are stable and never reused; new goods are appended (dozens by the last age).
// 2b: coal (raw; counts in the stock when loaded; burnt as fuel), iron ore (raw), iron (made), passengers (people, not
// a thing in the stock: they wait at stations and ride in coaches like a good, so the same lists carry them).
// 3: clay (raw; counts when loaded; not in the tray), bricks and steel (made; in the tray, spent).
enum class Good : uint8_t { Logs = 0, Timber = 1, Coal = 2, IronOre = 3, Iron = 4, Passengers = 5, Clay = 6, Bricks = 7,
                            Steel = 8, Oil = 9, Diesel = 10, Cement = 11 };  // 4a: oil, diesel, cement (rule 26)
constexpr int kGoodCount = 12;
struct GoodInfo {
  Good good = Good::Logs;
  const char* key = "";   // language and picture key: "logs", "timber", "coal", "iron_ore", "iron", "passengers"
                          // (the picture is "good_<key>")
  const char* name = "";  // English: "Logs", "Timber", "Coal", "Iron ore", "Iron", "Passengers"
  bool raw = false;       // cut, dug or grown at a source on the map (else made at a works)
  bool spent = false;     // 2b: a good of the stock strip (it pays for things or is burnt): timber, coal, iron
  bool people = false;    // 2b: passengers
};
const GoodInfo& good_info(Good g);
const char* good_key(Good g);
const char* good_name(Good g);

struct GoodAmount {
  Good good = Good::Logs;
  int64_t amount = 0;
  friend bool operator==(const GoodAmount& a, const GoodAmount& b) { return a.good == b.good && a.amount == b.amount; }
};
// What a refused command lacks: "needs 12, you have 5" (need > have).
struct GoodShort {
  Good good = Good::Timber;
  int64_t need = 0;
  int64_t have = 0;
};

// ---- the stock ----

int64_t stock(const Sim& sim, Good g);
// One entry per good in play (the stock strip's chips), in good order, zero counts included.
std::vector<GoodAmount> stock(const Sim& sim);
// The goods in play now (2a: logs and timber). The strip shows a locked chip after them for the next good.
std::vector<Good> goods_in_play(const Sim& sim);
// Bumped whenever a stock count changes (the strip ticks its numbers when it changes).
uint64_t stock_revision(const Sim& sim);

// ---- sources and works ----

// Raw sources lie on the map (the map maker places them); works the player places. One table of kinds.
// 2b: the coal pit and the ore mine (sources, asleep until their node opens), the ironworks (two inputs).
// 3: the clay pit (a source the turn places, awake), the brickworks (clay into bricks), the steelworks (iron and coal
// into steel; 4 x 3).
enum class WorksKind : uint8_t { Camp = 0, Sawmill = 1, CoalPit = 2, OreMine = 3, Ironworks = 4, ClayPit = 5,
                                 Brickworks = 6, Steelworks = 7, OilWell = 8, Refinery = 9, CementWorks = 10 };  // 4a
constexpr int kWorksKindCount = 11;
struct WorksKindInfo {
  WorksKind kind = WorksKind::Camp;
  const char* key = "";   // "camp", "sawmill", "coal_pit", "ore_mine", "ironworks" (language key "works_<key>",
                          // picture "works_<key>")
  const char* name = "";  // English: "Woodcutters' camp", "Sawmill", "Coal pit", "Ore mine", "Ironworks"
  bool source = false;    // a raw source: placed by the map maker, never by the player, cannot be removed
  uint8_t w = 2, h = 2;   // footprint in tiles along x and y, unrotated (a rotated works swaps them)
  std::vector<GoodAmount> takes;  // per unit made (a source: nothing)
  std::vector<GoodAmount> makes;  // per unit made
  int32_t ticks_per_unit = 0;     // one unit every this many ticks while it has what it takes
  int32_t pile_cap = 0;           // its output pile (what it made and has not handed on) holds at most this
};
const WorksKindInfo& works_kind_info(WorksKind k);
// The works the player can place now (the Works tool's tray), in kind order. Locked ones are left out.
std::vector<WorksKind> placeable_works(const Sim& sim);

// 3b (docs/rules/25-works-on-the-map.md): works on the map.
bool works_map(const Sim& sim);            // the map was made with MapOptions::works (and so is its save)
uint32_t start_camp(const Sim& sim);       // the camp a player begins at: the first view shows it (0: not a works map)
uint32_t start_works(const Sim& sim);      // the start sawmill, 10 to 18 tiles from the start camp (0: none found)
// The works a map pass placed for an age (1: the map maker's sawmills and ironworks; 2: the turn's brickworks and
// steelworks), in the order placed (the first is the one the turn's glide ends on).
std::vector<uint32_t> map_works(const Sim& sim, uint8_t age);
// 4a (docs/rules/26-the-third-age.md): the turn's focus for the camera: the present age's first works of the map (the
// third age: the first refinery; the second: the first brickworks), the source of its input nearest it, and the
// served town nearest it (no town served: the nearest town). Zeros before the second age or with none.
struct TurnFocus {
  uint32_t works = 0, source = 0, town = 0;
};
TurnFocus turn_focus(const Sim& sim);
// 4a (s4a-core-e, the guarantee): every source and works the map maker or a turn places keeps, on at
// least one side, a strip where a plain station of kSideStationTiles platform tiles along that side builds as it stands
// (no refusal). The first one found: the sides facing `toward` first (with `toward`, only those: dot product > 0), the
// strip centred on the side first. `ok` false: none (the station's ends and axis are then meaningless).
constexpr int kSideStationTiles = 4;
struct StationSide {
  bool ok = false;
  TileXY a, b;        // the station's ends (a BuildStation's a and b)
  Axis axis = Axis::X;
};
StationSide works_station_side(const Sim& sim, uint32_t works, const TileXY* toward = nullptr);

// Why nothing happens at a place, for a small picture over it (2a, added). None: all is well, or busy.
enum class Stall : uint8_t {
  None = 0,
  NoStation = 1,       // a source or works with no station in reach (a camp's pile fills and stays full)
  PileFull = 2,        // a source whose pile and station are both full: no train takes the goods away
  NoInput = 3,         // a works with nothing to work (a sawmill with no logs)
  ReachesNothing = 4,  // a station that reaches no source or works
  NothingFits = 5,     // a train standing at a station: goods wait here but none of its wagons takes them, or it
                       // waits for a full load of goods that never come here
  WaitsTurn = 6,       // a train standing at a station: goods it could take wait here, a train that came first takes them
  // 2b
  Asleep = 7,          // a source whose node is not open yet (a padlock; WorksView::locked_by is the node)
  LacksInput = 8,      // a works with some of what it takes but not all (an ironworks short of ore or of coal;
                       // WorksView::lacks says which)
  NoCoal = 9,          // a train crawling: its engine burns coal and the stock has none (age.h's TrainFuel)
  NoDiesel = 10,       // 4a: a train crawling: its engine burns diesel and the stock has none (rule 27)
};
const char* stall_key(Stall s);  // "stall_no_station", "stall_pile_full", ... ("" for None)

// 3 (docs/rules/22): one input of a works, for the chip's wells.
struct InputView {
  Good good = Good::Logs;
  int32_t pile = 0;       // waiting to be worked (drawn full at kInputPileShown)
  bool recent = false;    // some was set down in the last kInputRecentTicks
  bool lacking = false;   // its pile holds less than one unit takes (draw it red only then)
};
struct WorksView {
  uint32_t id = 0;
  WorksKind kind = WorksKind::Camp;
  TileXY tile;             // its south-west tile (lowest x and y)
  uint8_t w = 2, h = 2;    // as placed
  bool rotated = false;
  int8_t level = 0;        // the height of its levelled ground (all its corners are at this level)
  std::vector<GoodAmount> input;   // goods delivered and waiting to be worked (sawmill: logs), one per good it takes
  std::vector<GoodAmount> output;  // its own pile, one per good it makes (camp: logs not yet at a station;
                                   // sawmill: timber, shown only: the stock already counts it)
  bool working = false;    // made something in the last kWorkingTicks (saws turn, smoke rises)
  int64_t made = 0;        // units made since it stands (or since the map was made)
  std::vector<uint32_t> stations;  // stations that reach it, nearest first (ties: lower id)
  uint32_t sends_to = 0;   // a source: the station its goods go to (the nearest that reaches it), 0 when none
  Stall stall = Stall::None;  // NoStation, PileFull (sources), NoInput (works); 2b: Asleep (sources), LacksInput (works)
  // 2b
  uint32_t locked_by = 0;  // a source asleep until this node opens (0: awake); it cuts nothing and hands nothing on
  std::vector<Good> lacks; // a works: the goods it takes and has none of now (empty while it has all it needs)
  int32_t per_minute = 0;  // units a game minute while it works (1,800 ticks / its kind's ticks per unit)
  bool served = false;     // a source: a train has taken its goods at least once (DeedKind::SourcesServed)
  // 3
  std::vector<InputView> inputs;  // a works: every good it takes, in its kind's order (empty for a source)
  bool hands_on = false;   // a works: what it makes goes to the stations that reach it (iron from Steel on, ...)
  uint8_t age = 1;         // the age its kind belongs to (clay pits, brickworks, steelworks: 2)
  // 3b (docs/rules/25-works-on-the-map.md)
  bool founded = true;     // a works the player placed (removable); false: a works of the map (and every source)
  uint8_t placed_age = 0;  // a works of the map: the age whose pass placed it (1 the map maker, 2 the turn); 0 founded
  bool quiet = false;      // a works of the map nobody has fed yet: no smoke, no crew, no sound (wakes with its first
                           // load and stays awake). Asleep (locked_by, Stall::Asleep) is quiet too.
};
std::vector<WorksView> works(const Sim& sim);  // by id
bool works_view(const Sim& sim, uint32_t id, WorksView& out);
uint32_t works_at(const Sim& sim, TileXY t);   // the works on a tile (TileKind::Works, TileInfo::structure), else 0
// Bumped whenever anything a WorksView or a StationGoods shows may have changed: a works built or removed, its piles,
// goods waiting at stations, any building (stations come and go).
uint64_t works_revision(const Sim& sim);

// A works in a command's outcome.
struct WorksAt {
  uint32_t id = 0;
  WorksKind kind = WorksKind::Sawmill;
  TileXY tile;
  uint8_t w = 3, h = 2;
  bool rotated = false;
};

// ---- stations: reach and goods waiting ----

struct StationGoods {
  uint32_t station = 0;
  std::vector<GoodAmount> waiting;  // goods waiting to be loaded, only those above 0, in good order
  std::vector<uint32_t> reaches;    // works it reaches, by id
  std::vector<Good> gives;          // goods that come in here (a source it reaches sends them here)
  std::vector<Good> takes;          // goods it takes off trains (a works it reaches uses them)
  Stall stall = Stall::None;        // ReachesNothing
};
StationGoods station_goods(const Sim& sim, uint32_t station);
// For the station tool's ghost: the works a station on the rectangle a..b would reach (joining counts the station's
// other tiles too), by id.
std::vector<uint32_t> works_in_reach(const Sim& sim, TileXY a, TileXY b);

// ---- wagons and what they hold ----

// The good a vehicle kind carries and how much (false: it carries nothing yet; engines never do).
// Log wagon: logs, 20. Open wagon: timber, 20. Covered van: nothing yet.
// 2b: coal wagon: coal, 20. Ore wagon: iron ore, 20. Flat wagon: iron, 20. Coach: passengers, kCoachSeats.
// (On a map without MapOptions::mines no passengers, coal, ore or iron exist, and TrainCargo::carries is false for
// those wagons, as in 2a.)
bool vehicle_carries(VehicleKind k, Good& good, int32_t& capacity);
// 3: what a vehicle kind carries in this game now: the covered van carries bricks from Brick and stone on, every goods
// wagon 30 with Steel wagons; on a map without the age the older wagons only (as TrainCargo shows them).
bool vehicle_carries(const Sim& sim, VehicleKind k, Good& good, int32_t& capacity);
struct VehicleLoad {
  VehicleKind kind = VehicleKind::TankEngine;
  bool carries = false;
  Good good = Good::Logs;
  int32_t amount = 0;
  int32_t capacity = 0;
  uint32_t from = 0;  // the station its load was taken on at (it is never unloaded there); 0 when empty
};
struct TrainCargo {
  std::vector<VehicleLoad> vehicles;  // front to back, as TrainInfo::vehicles
  bool unloading = false;             // standing at a station, handing goods over now
  bool loading = false;               // standing at a station, taking goods on now
  bool waiting_full_load = false;     // standing for a full load with nothing to take yet
  bool waiting_turn = false;          // standing while a train that came first takes the goods waiting here
  Stall stall = Stall::None;          // NothingFits, WaitsTurn (only while standing at a station)
};
TrainCargo train_cargo(const Sim& sim, uint32_t train);

// The full-load flag on a station order (Order::full_load): the train stays until every wagon that carries a good is
// full. Not an undo step (as the other order commands).
struct SetOrderFullLoad {
  uint32_t train = 0;
  int32_t index = 0;
  bool full_load = true;
};

// ---- research ----

// What a node opens. The bar dims a locked button and shows the node's picture that opens it.
enum class Unlock : uint8_t {
  Signals = 0,
  TenderEngine = 1,
  LongBridges = 2,
  Tunnels = 3,
  // 2b
  CoalPits = 4,       // the coal pits wake; coal counts in the stock
  CoalWagon = 5,
  BigStations = 6,    // stations of more than kStationTilesStart platform tiles (up to kStationTilesBig)
  TownSupplies = 7,   // towns want timber and coal
  OreMines = 8,       // the ore mines wake
  Ironworks = 9,      // the ironworks can be placed
  OreWagon = 10,
  FlatWagon = 11,
  GoodsEngine = 12,
  LongTrains = 13,    // trains of more than kWagonsStart wagons
  IronBridges = 14,   // bridges longer than kLongBridgeMax tiles head to head (paid in iron)
  GrandStations = 15, // stations of more than kStationTilesBig platform tiles (the tiles beyond paid in iron)
  NextAge = 16,       // the age's gate: opening it closes the first age (age.h: age_closed)
  // 3: the second age (docs/rules/24-the-second-age.md)
  ClayPits = 17,      // Brick and stone: clay counts in the stock (the pits are placed by the turn, awake)
  Brickworks = 18,
  ClayWagon = 19,
  BrickVan = 20,      // the covered van carries bricks
  TownBricks = 21,    // Brick towns: towns want bricks
  Steelworks = 22,    // Steel
  IronRides = 23,     // Steel: an ironworks hands its iron to the stations that reach it
  DeepPits = 24,      // coal pits dig kDeepPitTicksPerCoal
  Viaducts = 25,      // the brick viaduct (BridgeKind::Viaduct)
  ExpressEngine = 26,
  HeavyEngine = 27,
  SteelWagons = 28,   // goods wagons carry kWagonCapacitySteel
  VeryLongTrains = 29,// trains of up to kWagonsLong wagons
  NextAge2 = 30,      // the second age's gate
  // 3b (docs/rules/25-works-on-the-map.md)
  Founding = 31,      // the Works tool: the player may found works of the kinds whose node is open (a works map)
  // 4a: the third age (docs/rules/26-the-third-age.md; its ids after rule 25's)
  OilWells = 32,      // Oil (opens in the turn): oil counts in the stock, the wells are awake
  Refinery = 33,
  TankWagon = 34,
  Wagtail = 35,       // Diesel engines
  CementWorks = 36,   // Cement: the cement works wake
  DeepWells = 37,     // oil wells pump kDeepWellTicksPerOil
  TownCement = 38,    // Modern towns: towns want cement; flats
  CementHopper = 39,
  Swift = 40,         // Mainline diesel
  Godwit = 41,        // Heavy diesel
  ConcreteViaducts = 42,
  BogieWagons = 43,   // goods wagons carry kWagonCapacityBogie
  NextAge3 = 44,      // the third age's gate (no turn after it)
};
constexpr int kUnlockCount = 45;
// "signals", "tender_engine", "long_bridges", "tunnels", "coal_pits", "coal_wagon", "big_stations", "town_supplies",
// "ore_mines", "ironworks", "ore_wagon", "flat_wagon", "goods_engine", "long_trains", "iron_bridges",
// "grand_stations", "next_age"; 3: "clay_pits", "brickworks", "clay_wagon", "brick_van", "town_bricks", "steelworks",
// "iron_rides", "deep_pits", "viaducts", "express_engine", "heavy_engine", "steel_wagons", "very_long_trains",
// "next_age2"; 3b: "founding"; 4a: "oil_wells", "refinery", "tank_wagon", "wagtail", "cement_works", "deep_wells",
// "town_cement", "cement_hopper", "swift", "godwit", "concrete_viaducts", "bogie_wagons", "next_age3"
const char* unlock_key(Unlock u);

enum class DeedKind : uint8_t {
  Made = 0,           // `target` of `good` made (a raw good: loaded) since the game began, for every node at once
                      // (23:45: selecting a node no longer gates counting; it only picks the goal card's node)
  TrainsRunning = 1,  // `target` trains under way at once (an engine, out of the depot, not stopped, not wrecked)
  TownsLinked = 2,    // `target` towns joined by track (a station within kTownLinkReach of each town's centre)
  Stations = 3,       // `target` stations
  TrainsOwned = 4,    // 2a 19:45: `target` trains owned (an engine and at least one wagon), held in a depot or not
  // 2b
  Carried = 5,        // `target` passengers set down at another town's station since the game began (`good`: Passengers)
  TownsServed = 6,    // `target` towns where passengers have been set down
  TownHouses = 7,     // a town the company serves (passengers set down there) has `target` houses (progress: the
                      // largest served town's houses; `tier`: the class a town of `target` houses is)
  SourcesServed = 8,  // `target` sources of kind `works` whose goods a train has taken
  NodesOpen = 9,      // `target` of the age's other nodes open (the gate: all of them)
  // 3
  ServedCities = 10,  // `target` towns the company serves (passengers set down there) with kCityHouses houses or more
  // 3d (docs/rules/28-demand.md): only on a demand map
  AsksMet = 11,       // `target` asks met since the age began (DeedView::since_age true)
};
const char* deed_key(DeedKind k);  // "deed_made", "deed_trains_running", "deed_towns_linked", "deed_stations",
                                   // "deed_trains_owned", "deed_carried", "deed_towns_served", "deed_town_houses",
                                   // "deed_sources_served", "deed_nodes_open"; 3: "deed_served_cities";
                                   // 3d: "deed_asks_met"
struct DeedView {
  DeedKind kind = DeedKind::Made;
  Good good = Good::Timber;  // Made
  int64_t target = 0;
  int64_t progress = 0;      // 0..target (Made: made since the game began; the others: how many hold now)
  bool done = false;         // Made: reached; the others: hold now (all must hold at once for the node to open,
                             // selected or not)
  // 2b
  WorksKind works = WorksKind::Camp;   // SourcesServed: the kind of source
  TownSize tier = TownSize::Hamlet;    // TownHouses: the class a town of `target` houses is (for the picture)
  // 3
  bool since_age = false;  // Made and Carried of a node of the second age: counted since its age began (the hover)
};
enum class NodeState : uint8_t {
  Later = 0,      // shown locked: comes in a later step, cannot be selected
  Waiting = 1,    // can be selected
  Selected = 2,   // the one the goal card shows (every node's deeds count, selected or not)
  Open = 3,       // done: what it opens is buildable
};
struct NodeView {
  uint32_t id = 0;
  const char* key = "";   // language and picture key: "node_signalling", ...
  const char* name = "";  // English
  NodeState state = NodeState::Later;
  int8_t col = 0, row = 0;          // its place in the tree (columns left to right)
  std::vector<uint32_t> after;      // the nodes its lines come from (drawn as lines; not a requirement in 2a)
  std::vector<Unlock> opens;
  std::vector<DeedView> deeds;
  uint64_t opened_tick = 0;         // Open: the tick it opened (a new value is the event)
  // 2b
  uint8_t age = 1;                  // the age it belongs to (1; the Later node beyond the gate: 2). 3: after the turn
                                    // the second age's nodes are listed too (age 2), Oil beyond its gate (age 3)
  bool gate = false;                // the age's gate (The next age): opening it closes the age
};
constexpr uint32_t kNodeSignalling = 1;
constexpr uint32_t kNodeStrongerEngine = 2;
constexpr uint32_t kNodeBridgesTunnels = 3;
constexpr uint32_t kNodeBrickStone = 4;  // later (2b: the first node of the next age, shown locked beyond the gate)
constexpr uint32_t kNodeNextAge = 5;     // 2a: later. 2b (a map with mines): the age's gate
// 2b: the first age's other nodes (a map with MapOptions::mines; without it research_nodes() is 2a's five)
constexpr uint32_t kNodeCoal = 6;
constexpr uint32_t kNodePassengerService = 7;
constexpr uint32_t kNodeTownSupplies = 8;
constexpr uint32_t kNodeIron = 9;
constexpr uint32_t kNodeGoodsEngine = 10;
constexpr uint32_t kNodeGrand = 11;      // Iron bridges and big stations
// 3: the second age's nodes (listed once the age has turned; before it research_nodes() is the first age's eleven).
// Brick and stone (kNodeBrickStone, 4) is its first node: it opens in the turn.
constexpr uint32_t kNodeBrickTowns = 12;
constexpr uint32_t kNodeSteel = 13;
constexpr uint32_t kNodeDeepPits = 14;
constexpr uint32_t kNodeViaducts = 15;
constexpr uint32_t kNodeExpress = 16;
constexpr uint32_t kNodeHeavy = 17;
constexpr uint32_t kNodeSteelWagons = 18;
constexpr uint32_t kNodeLongTrains2 = 19;
constexpr uint32_t kNodeThirdAge = 20;   // the second age's gate
constexpr uint32_t kNodeOil = 21;        // Later: the third age, shown beyond the gate
// 3b (docs/rules/25-works-on-the-map.md): only on a map made with MapOptions::works, in the first age's tree (col 3,
// row 2, after Iron); the first age's gate asks for it open too. A map without works has no node 22.
constexpr uint32_t kNodeFounding = 22;
// 4a: the third age (docs/rules/26-the-third-age.md): Oil (21) is its first node and opens in the turn
constexpr uint32_t kNodeDieselEngines = 23;
constexpr uint32_t kNodeCement = 24;
constexpr uint32_t kNodeDeepWells = 25;
constexpr uint32_t kNodeModernTowns = 26;
constexpr uint32_t kNodeMainlineDiesel = 27;
constexpr uint32_t kNodeHeavyDiesel = 28;
constexpr uint32_t kNodeConcreteViaducts = 29;
constexpr uint32_t kNodeBogieWagons = 30;
constexpr uint32_t kNodeFourthAge = 31;   // the third age's gate: met by its deeds, no turn after it
constexpr uint32_t kNodeElectricity = 32; // Later: the fourth age, shown beyond the gate
std::vector<NodeView> research_nodes(const Sim& sim);  // by id
bool research_node(const Sim& sim, uint32_t id, NodeView& out);
uint32_t selected_node(const Sim& sim);  // 0: none
// The node that opens `u`, while it is still shut; 0 when it is open (always 0 in sandbox).
uint32_t locked_by(const Sim& sim, Unlock u);
// The node that opens buying this vehicle kind (0: open).
uint32_t vehicle_locked_by(const Sim& sim, VehicleKind k);
// Bumped whenever a node's state or a deed's progress changes (the live deeds are looked at twice a second).
uint64_t research_revision(const Sim& sim);

// Select the node the goal card shows (0: none). Not an undo step. Refused for a Later or Open node. Every node opens
// the moment all its deeds hold, selected or not; when the selected node opens, the next waiting one is selected.
struct SelectNode {
  uint32_t node = 0;
};

// ---- costs ----

// Building commands carry their cost in Outcome::cost and are refused with Reason::NotEnoughGoods and
// Outcome::missing when the stock is short; a locked command is refused with Reason::Locked and Outcome::locked_by.
// Both keep the outcome's lists (pieces_added, bridges_added, ...) so the preview can draw the ghost in red.
// The cost of buying a vehicle now (the buy tray's chips; empty: free). The first engine is free while the company
// has none.
std::vector<GoodAmount> vehicle_cost(const Sim& sim, VehicleKind k);

// ---- works commands (undo steps) ----

// Place a works the player may place (2a: the sawmill; 2b: the ironworks, 4 x 3, once its node is open) with its
// south-west tile on `tile`; rotated swaps its footprint (3 x 2 becomes 2 x 3). The land under it is levelled (land that adjusts); the tiles must be free land.
struct BuildWorks {
  TileXY tile;
  WorksKind kind = WorksKind::Sawmill;
  bool rotated = false;
};
// Remove the works on `tile` (any of its tiles). Sources cannot be removed. Its piles go with it.
struct RemoveWorks {
  TileXY tile;
};

// ---- events (for the news tray) ----

// Not saved: a fresh load starts with none. Each has a sequence number that only grows; the game asks for those after
// the last it has seen. The last 64 are kept.
enum class ChainEventKind : uint8_t {
  FirstArrival = 0,  // the first time `good` is loaded or unloaded at `station` (train `train`)
  FirstMade = 1,     // `works` made its first unit of `good`
  NodeOpened = 2,    // research `node` opened
  // 2b
  TownGrew = 3,      // `town` reached a new class (`tier`); `tile` its centre
  HouseBuilt = 4,    // a building site in `town` became a house (`tile`)
  AgeClosed = 5,     // the gate opened: the first age is done (sent after its NodeOpened)
  CoalOut = 6,       // an engine found the stock out of coal: trains crawl (`train` the first one)
  CoalBack = 7,      // coal is in the stock again and no train crawls
  SourceWoke = 8,    // source `works` woke (its node opened); `tile` its south-west tile
  SiteStarted = 9,   // a building site began in `town` at `tile` (a house or a piece of street)
  HouseRebuilt = 10, // round 2: a house in `town` at `tile` stands again, rebuilt larger (or as a landmark)
  CoalLow = 11,      // round 2: the coal chip's warning came on (FuelView::low): engines burn and little is left
  // 3 (docs/rules/23-the-step-into-an-age.md): sent in the turn's tick, after the gate's NodeOpened and AgeClosed:
  AgeBegan = 12,     // the age `age` began (the event plays); then a SourceWoke per new source, a TownRedressed per
                     // town, and NodeOpened for the age's first node
  TownRedressed = 13,// `town` re-dressed `count` houses in the new age's manner (`tile`: its centre)
  // 3b (docs/rules/25-works-on-the-map.md): the turn placed a works of the new age on the map (after the SourceWokes):
  WorksAppeared = 14,// `works` (`tile` its south-west tile, `good` what it makes); also for a sandbox's later ages
  // 4a (docs/rules/27-diesel.md): diesel's twins of CoalLow, CoalOut, CoalBack
  DieselLow = 15,
  DieselOut = 16,      // `train` the first one crawling
  DieselBack = 17,
  // 3d (wb/demand.h, docs/rules/28-demand.md), only on a demand map:
  AskOpened = 18,      // `town` asks for `amount` of `good`, giving `gift` houses (`invitation`: no station serves it
                       // yet, its ticket is dimmed); `tile` its centre
  AskMet = 19,         // `town`'s ask for `amount` of `good` is met: `gift` houses come; `tile` its centre
  TownStalled = 20,    // `town` is at its room and waits for its ask of `good` (once, until released); `tile` its centre
  TownReleased = 21,   // `town` grows again (its ask was met); `tile` its centre
  StockOwes = 22,      // a delivery to `town`'s ask at `station` took the stock of `good` below nothing: `amount` owed
  StockPaid = 23,      // what the works made filled the hole: the stock of `good` is at nothing or above again
  // 3d, s3d-core-b (docs/rules/28-demand.md, "A town hemmed in"): only for a town a station serves (or the invitation)
  TownHemmedIn = 24,   // `town` has no plot or street left for its next gift of `gift` houses: no new ask opens
  TownFreed = 25,      // `town` has room for its next gift again (track taken away, land freed): its next ask may open
};
struct ChainEvent {
  uint64_t seq = 0;
  uint64_t tick = 0;
  ChainEventKind kind = ChainEventKind::FirstArrival;
  Good good = Good::Logs;
  uint32_t station = 0, works = 0, node = 0, train = 0;
  TileXY tile;  // where to look (the station's first tile, the works' south-west tile; NodeOpened: none)
  // 2b
  uint32_t town = 0;
  TownSize tier = TownSize::Hamlet;
  // 3
  uint8_t age = 0;      // AgeBegan: the age that began
  int32_t count = 0;    // TownRedressed: houses re-dressed
  // 3d
  int32_t amount = 0;   // AskOpened, AskMet: the ask's amount; StockOwes: what is owed now
  int32_t gift = 0;     // AskOpened, AskMet: the houses the ask gives
  bool invitation = false;  // AskOpened: the town has no station yet (the dimmed ticket)
};
std::vector<ChainEvent> chain_events(const Sim& sim, uint64_t after_seq);

// ---- sandbox ----

// Everything open and free; research does not count. Not an undo step (logged and replayed like the others).
struct SetSandbox {
  bool on = true;
};
bool sandbox(const Sim& sim);

}  // namespace wb
