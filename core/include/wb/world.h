// The world: all game state, plus the caches derived from it.
//
// State changes only inside World::step() and World::execute(). Everything in
// the "state" part is saved, loaded and hashed field by field; everything in
// the "derived" part can be rebuilt from state and is never saved or hashed.
#pragma once

#include <string>
#include <vector>

#include "wb/air.h"
#include "wb/command.h"
#include "wb/content.h"
#include "wb/demand.h"
#include "wb/map.h"
#include "wb/plan.h"
#include "wb/pool.h"
#include "wb/rng.h"
#include "wb/station.h"
#include "wb/track.h"
#include "wb/types.h"
#include "wb/water.h"

namespace wb {

constexpr u32 kSnapshotVersion = 8; // 7: 16 cargo slots; 8: industries through service (night 3, the cargo web)
constexpr int kMaxCompanies = 8;

// ---- Calendar --------------------------------------------------------------
// Calendar time (the date, the season) runs at its own pace, separate from
// economy time (the tick counter). A calendar year has 365 days.
constexpr i32 kDaysPerYear = 365;
constexpr u32 kDefaultTicksPerYear = 20 * 60 * kTicksPerSecond; // 20 minutes at normal speed
// Economy time is fixed: it never changes with the calendar pace. An economy month is
// 3,000 ticks (balance::kMonthTicks), so by default an economy year is a calendar year.

struct Calendar {
    i32 year = 1905;
    u32 num = 0;                     // ticks into the current year at the current pace
    u32 den = kDefaultTicksPerYear;  // ticks per calendar year
    bool frozen = false;

    i32 day_of_year() const { return static_cast<i32>((static_cast<u64>(num) * kDaysPerYear) / den); } // 0..364
    // Fraction of the year elapsed, Q16 (0 = 1 January 00:00, 65536 would be the next 1 January).
    u32 year_q16() const { return static_cast<u32>((static_cast<u64>(num) << 16) / den); }
    // Season value, Q16: 0 = start of spring (1 March), 0x4000 = start of summer (1 June),
    // 0x8000 = start of autumn (1 September), 0xC000 = start of winter (1 December).
    u32 season_q16() const;
};

void calendar_month_day(i32 day_of_year, i32& month, i32& day); // month 1..12, day 1..31

// ---- Towns -------------------------------------------------------------------
// A house is a map object whose type has a population. It belongs to the nearest town.
struct House {
    u32 object = kNoId;   // the map object
    u32 tile = 0;         // the tile it stands on (its footprint's south-west tile)
    u16 population = 0;
    u16 rem_passengers = 0; // thousandths of a passenger not yet offered
    u16 rem_mail = 0;
    i16 built = 0;          // the calendar year it was built (one the map placed: a year its type was built in)
};

// A building site (docs/core/api.md 17.5): a building replaced, or a new one going up, in stages
// the player watches. Its tiles are blocked from the start; the old buildings stand until the
// demolition begins.
enum SiteStage : u8 {
    kSiteScaffold = 0, // a fence round the old building, scaffolding on it
    kSiteDemolish = 1, // the old building comes down: a machine, dust, a heap of rubble
    kSiteCleared = 2,  // a cleared site: mud, puddles, materials; then the foundations
    kSiteFrame = 3,    // a crane and the frame rising storey by storey, then the building in scaffolding
};
constexpr u16 kSiteNoType = 0xFFFF; // a site that is cleared and left (a demolition, a town in decline)
struct Site {
    u32 id = 0;                  // per town
    u16 type = kSiteNoType;      // what goes up (index into Content::objects)
    u8 rot = 0;                  // its rotation (its front faces the road)
    i16 x0 = 0, y0 = 0, x1 = 0, y1 = 0; // the tiles it covers, inclusive
    u8 stage = kSiteScaffold;
    u32 stage_from = 0;          // the tick the stage began ...
    u32 stage_to = 0;            // ... and the tick it ends
    u32 started = 0;             // the tick the site began
    std::vector<u32> old;        // the map objects it replaces, standing until the demolition
    u16 people = 0;              // the new building's population
};

struct TownMonth {
    u32 passengers_offered = 0; // what the houses produced ...
    u32 passengers_carried = 0; // ... and what a station took
    u32 mail_offered = 0;
    u32 mail_carried = 0;
};

// The town's plan, from the map (the county generator): what it will build as it grows.
enum PlotKind : u8 { kPlotHousing = 0, kPlotCentre = 1, kPlotIndustry = 2, kPlotStationQuarter = 3, kPlotPark = 4, kPlotKinds = 5 };
enum ReserveKind : u8 { kReserveRingRoad = 0, kReserveGrowth = 1, kReserveStationQuarter = 2, kReserveKinds = 3 };
struct PlanRoad {
    i16 x = 0, y = 0;
    u16 road = 0;        // as Tile::road (class, edges, surface)
    u32 opens_at = 0;    // the population at which the town lays it
    bool opened = false;
};
struct PlanArea {
    i16 x0 = 0, y0 = 0, x1 = 0, y1 = 0; // tiles, inclusive
    u8 kind = 0;                         // PlotKind for a block, ReserveKind for a reserve
};

struct Town {
    WorldId world = kHomeWorld; // the world it is on
    std::string name;
    i32 cx = 0; // centre tile
    i32 cy = 0;
    std::vector<House> houses;
    u32 population = 0;
    TownMonth month;      // the economy month so far
    TownMonth last_month;
    bool visited = false; // a train has called at a station of this town
    // Slice 2: growth (spec 08 4.4) and its want (4.6).
    i32 budget = 0;       // thousandths of a growth step
    u16 steps_left = 0;   // growth steps still to take this month ...
    u16 step_every = 0;   // ... one every this many ticks
    u16 step_wait = 0;
    i32 service = 0;      // per mille, worked out at the start of the month from last month
    u32 grown = 0;        // houses it has built
    bool no_room = false; // its last growth step found no plot
    u32 received_month[kMaxCargo] = {}; // deliveries to the town itself (not to an industry in it)
    u32 received_last[kMaxCargo] = {};
    std::vector<PlanRoad> plan_roads;    // in the order it lays them
    std::vector<PlanArea> plan_blocks;
    std::vector<PlanArea> plan_reserves;
    // Through the decades (docs/core/api.md 17.5).
    std::vector<Site> sites;
    u32 next_site = 1;
    i32 cal_month = -1;       // the calendar month (year * 12 + month - 1) it last planned for; -1 before its first
    u32 trend_base = 0;       // its population when the calendar first reached it ...
    i32 trend_q16 = 0;        // ... and the calendar year then (Q16): it follows the county's trend from there
    i32 fortune = 1000;       // per mille of the trend it heads for: 1000 unserved, up to 3000 served well for years
    u32 target = 0;           // the population it heads for this month
    u16 renew_left = 0;       // renewals still to start this month
    u16 decline_left = 0;     // buildings it gives up this month
    u16 pressure = 0;         // land pressure: growth steps that found no plot lately (an eighth forgotten a month)
    u16 grow_from = 0;        // growth looks for plots this far from the centre on (where it last built); 0 each January
    u16 spread = 0;           // tiles it reaches beyond its size's radius: three months out of room add one (to 30)
    u16 streets_left = 0;     // new street tiles it may still lay this month
    // Destinations (docs/core/api.md 19): where its people go, kept monthly.
    std::vector<PlaceFlow> flows;
};

// ---- Industries ------------------------------------------------------------------
struct IndustryCargo {
    u32 produced_month = 0;    // what it made (primary, processing) ...
    u32 produced_last = 0;
    u32 transported_month = 0; // ... and what a station took
    u32 transported_last = 0;
    u32 received_month = 0;    // what was delivered to it
    u32 received_last = 0;
    u32 stock = 0;             // processing: delivered and not yet used
    u16 rem = 0;               // tenths of a month's output not yet made
    // Service (docs/mechanics/09-industries.md 7.4): a primary output's level (units a month before
    // the era curve; 0: the type's base, not yet reviewed), the last month at least 60 % of it was
    // carried, and the last three months' production and carriage.
    i32 level = 0;
    i32 good_month = -1000;
    u32 prod3[3] = {0, 0, 0};
    u32 trans3[3] = {0, 0, 0};
};
// Closed: it stands derelict for kIndustryDerelictMonths (makes and takes nothing), then its yard is cleared.
enum IndustryState : u8 { kIndustryOpen = 0, kIndustryClosing = 1, kIndustryClosed = 2 };
constexpr i32 kIndustryDerelictMonths = 60;
// How an industry looks (the art's overlays, docs/core/api.md 15.7): running, struggling (its
// service falling, idle, or under notice), closed (derelict).
enum IndustryLook : u8 { kLookRunning = 0, kLookStruggling = 1, kLookClosed = 2 };
// The one thing an industry's window says about it (docs/mechanics/09-industries.md 4.10).
enum IndustryWhy : u8 {
    kWhyIndSteady = 0, kWhyIndUnserved = 1, kWhyIndRising = 2, kWhyIndFallingDropped = 3, kWhyIndFallingUnserved = 4,
    kWhyIndClosing = 5, kWhyIndIdleWorks = 6, kWhyIndWaitingForInput = 7, kWhyIndAtCapacity = 8, kWhyIndConsumer = 9
};
// Why a level last changed (docs/mechanics/09-industries.md 7.4).
enum IndustryChange : u8 { kChangeNone = 0, kChangeWellServed = 1, kChangeServed = 2, kChangeDropped = 3, kChangeUnserved = 4 };

struct Industry {
    WorldId world = kHomeWorld; // the world it is on
    std::string name;
    u16 type = 0;  // index into Content::industries
    i32 x = 0;     // its south-west tile; the footprint is the type's
    i32 y = 0;
    i32 level = 0; // the height its yard stands at (the highest corner of the footprint)
    u32 town = kNoId;
    u16 cap_rem = 0; // processing: tenths of a month's capacity carried over
    IndustryCargo cargo[kMaxCargo];
    // Its life (docs/mechanics/09-industries.md 7.5, 7.6).
    u8 state = kIndustryOpen;
    i32 closes_month = 0;     // closing: the economy month it goes
    u16 failing_months = 0;   // months in a row it has been failing
    u16 ok_months = 0;        // closing: months in a row it has not been
    i32 opened_month = 0;     // the economy month it opened (0: with the map)
    u8 last_change = kChangeNone;
    std::vector<PlaceFlow> flows; // destinations of its freight (docs/core/api.md 19)
};

// ---- Depots --------------------------------------------------------------------
// One tile with a stub of track. Trains are bought here and enter the network through `entry`.
struct Depot {
    WorldId world = kHomeWorld; // the world it is on
    std::string name;
    u8 owner = 0;
    u32 tile = 0;
    u8 entry = kEdgeS; // the edge its track leaves by (a road depot: its door)
    u8 mode = kModeRail; // Mode: a railway depot, a road depot, a shipyard (docs/core/api.md 20.1)
};

// ---- Stations, lines, trains -------------------------------------------------
struct StationCargo {
    bool active = false;   // a train that carries this cargo calls here: the station collects it
    bool accepted = false; // the buildings in reach want it: deliveries here are paid
    u16 accept_points = 0; // 100 are needed
    u32 waiting = 0;       // units on the platform
    i32 rating = 0;        // 0..1000
    u32 since = 0;         // ticks since a train that carries it last stood here (as of the last rating update)
    u32 served_tick = 0;   // when a train that carries it last stood here
    i32 last_age_permille = 0; // how far through its design life the last train that loaded some was
    u16 carry = 0;         // thousandths of a unit offered by the houses and not yet a whole one
    i32 last_speed_mm_s = 0; // top speed of the last train that loaded some
    u32 loaded_month = 0;  // statistics, this economy month and last
    u32 loaded_last = 0;
    u32 delivered_month = 0;
    u32 delivered_last = 0;
    u32 lost_month = 0;    // gave up waiting
    u32 lost_last = 0;
    // Destinations (docs/core/api.md 19); empty and zero under the anywhere rule.
    std::vector<CargoPacket> packets; // what waits, by destination and next stop; `waiting` is their sum
    u16 dest_carry = 0;               // thousandths of a unit from the volume factor not yet whole
    u32 transferred_month = 0;        // units that changed here
    u32 transferred_last = 0;
};

struct Station {
    WorldId world = kHomeWorld; // the world it is on
    std::string name;
    u8 owner = 0;
    std::vector<u32> tiles; // station track tiles, ascending tile index
    u32 ref_tile = 0;       // its oldest tile: distances for payment are measured from here
    u32 town = kNoId;       // the town it was built nearest to
    StationCargo cargo[kMaxCargo];
    std::vector<StationPart> parts; // its other parts: road stops and bays, quays, an airport (docs/core/api.md 20.1)
};

// A maximal row of station tiles along their track.
struct PlatformRun {
    u32 first_tile = 0; // lowest tile index (the south or west end)
    u8 axis = kAxisNone;
    i32 tiles = 0;
    u8 layer = 0;       // kLayerSurface, or kLayerGuide for a platform up on an elevated guideway
};

// The track a station tile's platform stands on: its guideway pieces when it is an elevated
// station (docs/core/api.md 17.8), else its surface pieces; and that layer.
inline u8 platform_pieces(const Tile& t) { return t.guide != 0 && t.track == 0 ? t.guide : t.track; }
inline u8 platform_layer(const Tile& t) { return t.guide != 0 && t.track == 0 ? 3 : 0; }

struct LineStop {
    u32 station = kNoId;
    u16 platform = 0;   // 0 any track, n = the n-th track of the station (in tile index order)
    u32 dwell_ticks = 0;
};

struct MoneyPair {
    i64 income = 0;
    i64 cost = 0;
};

struct Line {
    std::string name;
    u8 owner = 0;
    i32 speed_limit_mm_s = 0; // 0 = none
    std::vector<LineStop> stops;
    std::vector<u16> consist; // vehicle type indices, front first: what BuyTrain builds
    u8 mode = kModeRail;      // Mode, set by LineSetConsist from its vehicles; a road, water or air line's consist is one vehicle
    MoneyPair month;          // this economy month: what its trains earned and cost to run
    MoneyPair last_month;
    u32 carried_month[kMaxCargo] = {}; // units delivered, per cargo
    u32 carried_last[kMaxCargo] = {};
    i64 leg_income_month = 0;          // of its income: legs that ended in a change (docs/core/api.md 19)
    i64 leg_income_last = 0;
};

enum class TrainState : u8 {
    Limbo = 0,    // not on the map yet
    Idle = 1,     // on the track without a line to run
    Running = 2,  // accelerating or holding speed
    Braking = 3,  // slowing for a stop, a curve or a train ahead
    Dwelling = 4, // standing at a platform
    Starting = 5, // pulling away from a stand
    Blocked = 6,  // standing because the track ahead is taken
    NoRoute = 7,  // standing because the next stop cannot be reached
    InDepot = 8,  // bought and waiting in its depot for the way out to be clear
    Turning = 9,  // standing while the driver changes ends or the engine runs round
    Crashed = 10  // a wreck on the line until it is cleared (docs/mechanics/20-train-crashes.md)
};

// Why a train that is not moving is not moving. Train::blocked_by names the other train.
enum class WaitReason : u8 {
    None = 0,
    Loading = 1,        // at a platform, exchanging passengers and goods (or keeping its booked stop)
    TrackOccupied = 2,  // the track to the next stopping place is held by another train
    NoRoute = 3,        // no track leads to the next stop
    NoLine = 4,         // it has no line, or the line has fewer than two stops
    Turning = 5,        // changing direction
    NoPower = 6,        // it has no engine
    NoPlatform = 7,     // every platform it could use at its next station is taken
    HeadOn = 8,         // holding back to let a train through the single track ahead (blocked_by)
    Deadlocked = 9,     // it and the trains in its way are all waiting for each other (blocked_by is the next of them)
    Stopped = 10,       // in a depot it was sent to: it stays until it is given a line (or sold)
    BrokenDown = 11,    // a fault: it stands, then limps at half speed (old trains break down more often)
    Crashed = 12,       // it crashed (docs/mechanics/20-train-crashes.md): a wreck until cleared
    NeedsWires = 13,    // night 5: in its depot, and only its rail kind keeps it there (an electric train, no wires on the way)
};

constexpr u16 kLegDepot = 0xFFFF; // Leg::stop of a leg that ends in the depot the train is sent to

// What a train carries: part of a vehicle's load, with where and when it boarded.
struct CargoLoad {
    u8 vehicle = 0;         // index into Train::vehicles
    u8 cargo = 0;           // index into Content::cargo
    u16 amount = 0;
    u32 origin_station = kNoId;
    u32 origin_tile = 0;
    u32 loaded_tick = 0;
    // Destinations (docs/core/api.md 19); defaults under the anywhere rule.
    PlaceRef from;
    PlaceRef to;               // none = anywhere
    u32 target = kNoId;        // the station of `to` it makes for
    u32 next = kNoId;          // the station where it gets off next
    u32 transit = 0;           // ticks aboard on earlier legs
    i64 paid = 0;              // money paid on earlier legs
};

// One planned leg: the path leads to a stop at a platform.
struct Leg {
    u16 stop = 0;       // index into the line's stops, or kLegDepot
    u32 run_first = 0;  // path index of the first platform piece
    u32 run_last = 0;   // path index of the last platform piece
    u32 stop_idx = 0;   // where the head stops: path index ...
    i32 stop_off = 0;   // ... and offset in mm
};

// Consist totals, derived from the vehicle list.
struct TrainSpec {
    u8 needs = 0;         // RailKind it must run on: the most demanding of its vehicles
    i32 length_mm = 0;
    i64 mass_kg = 0;
    i64 power_w = 0;
    i64 tractive_n = 0;
    i32 max_speed_mm_s = 0;
    i32 brake_mm_s2 = 0;
};

// What every vehicle that carries cargo has, whatever its mode (docs/core/api.md 20.1): trains,
// road vehicles, ships and aircraft derive from it, so loading, unloading, transfers and payment
// are one function for all of them (carrier_exchange).
struct Carrier {
    WorldId world = kHomeWorld; // the world it is on
    u8 owner = 0;
    u32 line = kNoId;
    std::vector<u16> vehicles; // vehicle type indices, front first
    std::vector<CargoLoad> cargo;
    u32 last_station = kNoId;  // the station it stands at or last left
    u32 depot = kNoId;         // the depot it stands in (or leaves)
    WaitReason reason = WaitReason::None;
    bool loaded_last_step = false;
    i32 built_year = 0;        // the calendar date it was built: year ...
    u32 built_q16 = 0;         // ... and fraction of the year
    bool ever_left = false;    // it has left the depot it was bought in (until then it sells for what it cost)
    i64 price_paid = 0;
    u32 built_tick = 0;
    MoneyPair month;           // this economy month: earned, and cost to run
    MoneyPair last_month;
    i64 income_total = 0;
};

struct Train : Carrier {
    TrainState state = TrainState::Limbo;

    // Position: the head is `head_off` mm into path[head_idx]. The path holds the
    // pieces behind the head (the train's body follows them) and the planned
    // pieces ahead.
    std::vector<PathStep> path;
    u32 head_idx = 0;
    i32 head_off = 0;
    u32 frac_q = 0;        // sub-millimetre remainder of the head position, Q16
    i32 speed_q = 0;       // Q16 mm per tick
    i64 odometer_mm = 0;   // total distance run
    i32 last_move_q = 0;   // distance moved in the last tick, Q16 mm (for interpolation)
    u32 tail_idx = 0;      // first path step still reserved
    u32 res_idx = 0;       // last path step reserved
    u8 leg_count = 0;      // legs planned: legs[0] is being run, legs[1] is the one after
    Leg legs[2];
    u16 next_stop = 0;     // line stop the next leg to be planned leads to
    u32 dwell_left = 0;
    u32 retry_in = 0;      // ticks until the next attempt to find a route

    // Slice 1.
    std::vector<u8> vflags;     // per vehicle: bit 0 = it faces backwards (it kept its place when the train turned)
    u32 blocked_by = kNoId;     // TrackOccupied: the train that holds the track
    u32 turn_left = 0;          // Turning: ticks to go
    u32 stood = 0;              // ticks at the current platform
    bool emerging = false;      // leaving a depot: path[0] is the depot's track and the tail is still inside
    bool at_stop = false;       // it stands at a platform of last_station
    bool auto_dwell = false;    // ... and leaves when loading is done (the stop has no booked time)
    bool turned = false;        // it has changed direction at this stand (it does so once)
    bool claimed = false;       // it holds track ahead of it up to a signal or its platform
    bool on_sight = false;      // crashes on: it runs on unprotected track another train holds (docs/mechanics/20)
    bool deadlocked = false;    // found waiting in a ring of trains that wait for each other
    u32 deadlock_tick = 0;      // ... since when
    // Through time (docs/core/api.md 17.2).
    u32 breakdown_stop = 0;     // ticks it still stands after a fault
    u32 breakdown_slow = 0;     // ticks it still runs at half speed
    u8 fix = 0;                 // the ring's way out, on the train it concerns: 1 send it back, 2 recall it to a depot
    u32 need_since = 0xFFFFFFFFu; // the tick it first asked for track it has not got yet (the longest wait goes first)
    PieceRef wait_ref = 0;      // the piece it could not have, when it waits for track
    // Slice 2: depots and selling.
    u32 depot_target = kNoId;   // the depot it is sent to (SendToDepot), or kNoId
    bool hold = false;          // InDepot: it was sent here and stays
    bool turn_asked = false;    // TurnTrain: it brakes to a stand, then changes ends (docs/mechanics/03, "Turning round")

    TrainSpec spec;        // derived
};

// ---- Aircraft and airports (docs/core/api.md 21) ----------------------------------
// What an airport is doing (one per airport part).
struct AirportState {
    u32 station = kNoId;
    u16 layout = 0;
    i32 x0 = 0, y0 = 0;      // the footprint's south-west tile
    u8 rot = 0;
    i32 level = 0;           // the level the footprint stands at
    i32 built_year = 0;
    u8 owner = 0;
    u32 runway = kNoId;      // the aircraft that holds the runway (rolling, or on the approach and landing)
    u32 arrival = kNoId;     // the arrival given the next landing (sequenced; it takes the runway at the approach)
    std::vector<u32> stands; // per stand: the aircraft that holds it, or kNoId
    u8 wind_end = 0;         // 0 land and take off towards the layout's north end, 1 the south end
    u32 built_seq = 0;       // the undo record that built it (UndoRecord::seq), 0 none
};

struct Aircraft : Carrier { // vehicles = {type}; cargo: passengers and mail (CargoLoad::vehicle 0)
    u16 type = 0;             // vehicle type index
    AirPhase phase = AirPhase::InHangar;
    u32 airport = kNoId;      // the station whose airport it is on (ground phases), or kNoId in the air
    u32 dest = kNoId;         // the station it is bound for
    u16 next_stop = 0;        // index of the line stop it stands at or is bound for
    i16 stand = -1;           // the stand it holds (at `airport`, or at `dest` once cleared)
    u8 runway_end = 0;        // the direction it uses the runway in (AirportState::wind_end)
    bool cleared = false;     // an arrival that holds the destination's runway and a stand
    bool has_runway = false;  // it holds the runway of `airport` (departing) or `dest` (arriving)
    bool gear_down = true;
    bool reverse = false;     // pushing back: it moves tail first
    // Position in 1/256 mm (z: above level 0); heading.
    i64 px = 0, py = 0, pz = 0;
    Angle heading = 0;
    i32 speed_q = 0;          // Q16 mm per tick along the heading (negative pushing back)
    i32 climb_q = 0;          // Q16 mm per tick, + up
    i32 turn = 0;             // heading change in the last tick
    i64 prev_px = 0, prev_py = 0, prev_pz = 0; // the tick before (for interpolation)
    Angle prev_heading = 0;
    // A ground path: points in mm (map coordinates), followed in order.
    std::vector<i32> path;    // x0, y0, x1, y1, ...
    u32 path_at = 0;          // the point it heads for
    u32 release_at = 0xFFFFFFFFu; // ground: it gives the runway back on reaching this path point
    u32 wait = 0;             // ticks to the next loading step
    u32 asked_tick = 0;       // when it asked for the runway (first come, first served)
    u8 hold_slot = 0;         // its level in the stack while holding
    i64 rolled_mm = 0;        // wheel travel on the ground
    bool to_hangar = false;   // sent to the hangar: it stays there on arrival
    u32 stood = 0;            // ticks at the stand
};

// ---- Road vehicles (docs/core/api.md 20) -----------------------------------------
enum class RoadState : u8 {
    Idle = 0,          // on the road without a line to run
    InDepot = 1,       // in its depot (bought and waiting for the door to be clear, or sent there and stopped)
    LeavingDepot = 2,  // coming out of the door: drawn only once out of it
    EnteringDepot = 3, // going in at the door
    Driving = 4,
    Braking = 5,
    Starting = 6,
    Queued = 7,        // waiting behind another vehicle at a stop or bay (or in the queue for one)
    Loading = 8,       // at its place at a stop: doors open
    Crossing = 9,      // waiting at a level crossing for a train
    BrokenDown = 10,
    NoRoute = 11,      // no road leads to its next stop
};

// How a road vehicle crosses one tile (keeping left): straight on, the tight turn to the left,
// the wide turn to the right, turning round, into a bay (in, stand, turn, out the same way),
// out of a depot's door or in at it.
enum RoadMove : u8 { kMoveStraight = 0, kMoveLeft = 1, kMoveRight = 2, kMoveTurn = 3, kMoveBay = 4, kMoveDepotOut = 5, kMoveDepotIn = 6, kMoveLink = 7 };

struct RoadStep {
    u32 tile = 0;
    u8 entry = 0;  // Edge it comes in by (out of a depot: the door)
    u8 exit = 0;   // Edge it leaves by (== entry: it turns round, or a bay, or in at a depot door)
    u8 move = 0;   // RoadMove
    u16 len = 0;   // mm along its lane (the lane's own length: straights, the lane's share of the arcs at its ends)
    i32 deck_mm = -1; // on a bridge: the road's height there (mm); -1 on the ground
    // Geometry (docs/core/api.md 24.7), filled by road_fill_geometry from the map and the steps either side.
    i8 turn_in = 0, turn_out = 0; // the kink behind it and ahead of it whose fillet reaches into it: 45 degree steps, + right, 0 none
    u16 k_in = 0, k_out = 0;      // the fillet's tangent there, mm (0: a sharp corner or none)
    u16 d_in = 0, d_out = 0;      // how far that kink's node lies behind its entry / beyond its exit (mm): a wide
                                  // fillet reaches over several pieces of a plain run
    u16 curve = 0;                // on a big road curve: its index in Map::road_curves + 1, else 0
    u16 cpos = 0;                 // the piece's place along that curve
    i32 rmin_mm = 0;              // the tightest lane radius in the step (its speed), 0 straight
    u8 lane = 0;                  // a motorway lane, 0 the left one
    u16 bridge = 0;               // on a road bridge's deck: its index in Map::road_bridges + 1 (the tile is the one under it)
                                  // (kMoveLink: the slip-road link's index in Map::road_links + 1; the tile is the one beyond its B)
};

struct RoadVehicle : Carrier {
    RoadState state = RoadState::InDepot;
    std::vector<RoadStep> path; // the steps behind the front (the body and a trailer follow them) and ahead
    // The rest of its way beyond `path`, packed (tile, entry << 32, exit << 34, move << 36, bridge << 40): taken into
    // `path` as it gets near (a long way costs 8 bytes a step until then). goal_idx counts on through it.
    std::vector<u64> later; // (see above)
    u32 head_idx = 0;           // the front is head_off mm into path[head_idx]
    i32 head_off = 0;
    u32 frac_q = 0;             // sub-millimetre remainder, Q16
    i32 speed_q = 0;            // Q16 mm per tick
    i32 last_move_q = 0;        // moved during the last tick, Q16 mm (interpolation)
    i64 odometer_mm = 0;
    u16 next_stop = 0;          // the line stop it heads for
    u32 goal_idx = kNoId;       // path index of the step where it stands at its next stop ...
    i32 goal_off = 0;           // ... and where its front stops in it
    u8 slot = 0;                // the place it uses at the stop (0, 1)
    bool at_stop = false;       // it stands at its place at last_station
    u32 stood = 0;              // ticks at that place
    u32 retry_in = 0;           // ticks until it looks for a route again
    u32 still = 0;              // ticks it has not moved (outside a stop)
    u32 depot_target = kNoId;   // the depot it was sent to (it stays there), or kNoId
    bool hold = false;          // InDepot: it was sent here and stays
    u32 breakdown_stop = 0;     // ticks it still stands after a fault
    u32 breakdown_slow = 0;     // ticks it still runs at half speed
    i64 kerb_odo = -1;          // its odometer when it last pulled away from a kerbside stop (the screen eases it back into its lane), -1 none
    u8 mlane = 0;               // on a motorway: its lane (0 the outer, slow one; docs/core/api.md 24.6)
    u8 mlane_from = 0;          // the lane it is changing from, while mlane_t runs
    u16 mlane_t = 0;            // ticks left of a lane change (kLaneChangeTicks), 0 none
    i32 length_mm = 0;          // derived from its type
};

// A motorway the road authority will build (docs/core/api.md 24.6): the generator's plan for a running game.
struct MotorwayPlan {
    i32 opens = 0;     // the year it is laid
    i8 gen = -1;       // its generation then (-1: the year's)
    u8 state = 0;      // 0 waiting, 1 laid
    u16 tries = 0;     // years it could not be laid yet
    u32 built = 0;     // which of its interchanges are built (bit per interchange, the first 32)
    std::vector<std::pair<i32, i32>> points;       // its line, mm (road_polyline)
    std::vector<std::pair<i32, i32>> interchanges; // nodes where an interchange goes (half tiles)
};

// ---- Ships (docs/core/api.md 22, docs/mechanics/15-water.md 4.6) ----------------------------
enum class ShipState : u8 {
    InDepot = 0,      // in its shipyard (bought and waiting, or sent there and stopped)
    Leaving = 1,      // sliding out of the shipyard
    UnderWay = 2,     // moving along its route
    Slowing = 3,      // braking for a berth, a lock or a berth another ship holds
    Turning = 4,      // turning on the spot
    WaitingLock = 5,  // holding at a lock's gate
    InLock = 6,       // in the chamber while it fills or empties
    WaitingBerth = 7, // holding off a quay another ship holds
    Berthed = 8,      // alongside a quay, loading and unloading
    NoRoute = 9,      // no water leads to its next stop
    Idle = 10,        // no line
    Entering = 11,    // going into its shipyard
};

// A point of a ship's route, in millimetres.
enum ShipPointKind : u8 {
    kPointStart = 0,    // where the leg began
    kPointCorner = 1,   // the middle of a tile where the heading changes (rounded on screen)
    kPointLockWait = 2, // before a lock's gate: it stops here unless the lock is ready for it
    kPointChamber = 3,  // the middle of a lock's chamber: it stops while the lock works
    kPointBerth = 4,    // alongside the quay
    kPointDepot = 5,    // the shipyard's slipway
    kPointWay = 6,      // the middle of a tile on the way (where a lock's row ends)
};
struct ShipPoint {
    i32 x = 0;
    i32 y = 0;
    u8 kind = kPointCorner;
    u32 lock = kNoId; // kPointLockWait, kPointChamber: the lock
};

struct Ship : Carrier {
    ShipState state = ShipState::InDepot;
    std::vector<ShipPoint> route; // the leg: route[0] where it set out; it moves from route[seg] to route[seg + 1]
    u32 seg = 0;
    i32 seg_off = 0;              // mm along that stretch
    u32 frac_q = 0;               // sub-millimetre remainder, Q16
    i32 speed_q = 0;              // Q16 mm per tick
    i32 last_move_q = 0;          // moved in the last tick, Q16 mm (interpolation)
    i64 odometer_mm = 0;
    u16 next_stop = 0;            // the line stop it heads for
    u32 quay_station = kNoId;     // the quay it holds (berthed, or heading for): its station ...
    u8 quay_part = 0;             // ... and part index
    bool berth_claimed = false;   // it lies alongside that quay or is coming in to it: other ships hold off
    i32 berth_off = 0;            // where along the quay it lies: its middle, mm from the quay's first tile's end
    u16 heading = 0;              // 65536ths of a turn, counter-clockwise from east
    u16 turn_from = 0;            // Turning: from this heading ...
    i32 turn_by = 0;              // ... by this much (signed) ...
    u32 turn_left = 0;            // ... ticks to go of turn_total
    u32 turn_total = 0;
    ShipState after_turn = ShipState::UnderWay;
    u32 stood = 0;                // ticks at the berth
    u32 retry_in = 0;             // ticks until it looks for a route again
    u32 depot_target = kNoId;     // the shipyard it is sent to, or kNoId
    bool hold = false;            // InDepot: it was sent there and stays
    u32 lock_wait = kNoId;        // the lock it waits for or is in
    i32 z_mm = 0;                 // the water surface it floats on now
    i32 z_prev_mm = 0;            // ... and one tick before
};

// One economy month of a company's books. Every movement of money is in exactly one column.
struct Books {
    i64 income = 0;       // fares and freight
    i64 construction = 0; // track, earthworks, bridges, tunnels, stations, depots (salvage is negative)
    i64 vehicles = 0;     // trains bought
    i64 running = 0;      // running costs of trains
    i64 upkeep = 0;       // track and buildings
    i64 expenses() const { return construction + vehicles + running + upkeep; }
};

struct Company {
    std::string name;
    i64 money = 0;
    bool active = false;
    bool unlimited = false; // sandbox: nothing costs anything
    Books month;            // the economy month so far
    Books last_month;
    Books total;            // since the game began
    i64 upkeep_carry = 0;   // twelfths of a year's upkeep not yet charged
};

// ---- Undo ---------------------------------------------------------------------
// What a building command changed, kept so that it can be taken back exactly: every tile it
// touched as it was before and as it left it (a later change to one of them blocks the undo),
// the corners it moved, the loose objects it cleared, what it created, and the money it moved.
struct UndoTile {
    u32 index = 0;
    Tile before;
    Tile after;
};
struct UndoCorner {
    i16 x = 0;
    i16 y = 0;
    i8 before = 0;
    i8 after = 0;
};
struct UndoObject {
    u32 id = kNoId;
    MapObject object;
};
struct UndoRecord {
    u32 seq = 0;         // the number cmd::undo names
    u8 company = 0;
    u8 type = 0;         // CmdType of the command
    u32 tick = 0;
    i64 money = 0;       // what it cost (negative: what it paid out as salvage)
    std::vector<UndoTile> tiles;
    std::vector<UndoCorner> corners;
    std::vector<UndoObject> objects; // trees, hedges and props it cleared
    u32 station = kNoId;             // the station it created
    u32 depot = kNoId;               // the depot it created
    bool has_curves = false;         // it changed the big curves: Map::curves as they were before
    std::vector<TrackCurve> curves;
};

// ---- Events (output only, never read by the simulation) ----------------------
enum class EventType : u8 {
    TrainDeparted = 1, // a train id, b station id
    TrainArrived = 2,  // a train id, b station id
    TrainWhistle = 3,  // a train id, b 0 = about to depart
    TrackChanged = 4,  // track, bridges, tunnels or stations were edited
    LandChanged = 5,   // heights, ground, water or objects were edited
    CargoDelivered = 6,   // a train id, b station id, c cargo type, d units, value = what it paid
    TrainBought = 7,      // a train id, b depot id, value = the price
    TrainLeftDepot = 8,   // a train id, b depot id
    FirstTrainAtTown = 9, // a train id, b station id, c town id: worth a line in the news
    TrainLost = 10,       // a train id: no track leads to its next stop (b = the stop's station id)
    TrainTurned = 11,     // a train id, b station id, c 0 = reversed, 1 = the engine ran round
    MonthClosed = 12,     // a company, b the economy month that ended, value = its result (income minus expenses)
    Deadlock = 13,        // trains wait for each other in a ring: a, b, c, d = up to four of them (kNoId when
                          // fewer), value = how many there are. Reported once per ring.
    TrainEnteredDepot = 14, // a train id, b depot id
    TrainSold = 15,       // a train id (gone now), value = what it fetched
    HouseBuilt = 16,      // a town id, b the new house's map object id (a site finished)
    SiteStarted = 21,     // a town id, b the site id, c the type going up (kSiteNoType: cleared and left), d buildings it replaces
    RoadOpened = 22,      // a town id, b the tile: a road of its plan, or a new street
    EraBegins = 19,       // a the era (index into Content::eras), b the calendar year
    TrainBrokeDown = 20,  // a train id, c 1 = it stopped, 0 = it limps on
    TrainSentBack = 17,   // a train id, b the station it now runs back to, c 1 = the game did it to free a ring
    TrainRecalled = 18,   // a train id, b the depot it was lifted into, value = the fee, c 1 = the game did it
    TrainCrashed = 23,    // a the train that ran on sight, b the train it hit (kNoId: something else), value = what clearing costs
    WreckCleared = 24,    // a train id (gone now): its wreck is cleared and the line open (docs/mechanics/20)
    // Aircraft (docs/core/api.md 21; a is the aircraft id):
    AircraftBought = 140,     // b station (its hangar), value the price
    AircraftPushback = 141,   // b station
    AircraftTookOff = 142,    // b station, c runway end
    AircraftLanded = 143,     // b station, c runway end
    AircraftAtStand = 144,    // b station, c stand
    AircraftHolding = 145,    // b station: it began to circle
    AircraftLandingFee = 146, // b station, value the fee
    AircraftSold = 147,       // value what it fetched
    // Industries through time (docs/core/api.md 15.7; core 3's range 100 to 109).
    IndustryOpened = 100,  // a industry id
    IndustryClosing = 101, // a industry id, b the economy month it will close (0: the notice withdrawn)
    IndustryClosed = 102,  // a industry id (gone now), c its type
    IndustryChanged = 103, // a industry id, b cargo, c the new level, d the cause (IndustryChange)
    // Road vehicles (docs/core/api.md 20.3; Event::mode is kModeRoad). a is the road vehicle id.
    RoadVehicleBought = 60,      // b depot id, value = the price
    RoadVehicleLeftDepot = 61,   // b depot id
    RoadVehicleArrived = 62,     // b station id
    RoadVehicleDeparted = 63,    // b station id
    RoadVehicleEnteredDepot = 64,// b depot id
    RoadVehicleSold = 65,        // value = what it fetched
    RoadVehicleBrokeDown = 66,   // c 1 = it stopped
    RoadVehicleLost = 67,        // b the station it cannot reach
    CargoTransferred = 80, // a vehicle id, b station id, c cargo, d units, value = the leg's payment (docs/core/api.md 19)
    FirstArrival = 81,     // the first cargo from one place reached another: a the origin place's id, b the destination's,
                           // c cargo, d bits: 1 origin is an industry, 2 destination is an industry, 4 it changed on the way;
                           // value = the vehicle id (Event::mode its pool). News: wb::news_first_arrival.
    // Ships (docs/core/api.md 22.6; Event::mode is kModeWater). a is the ship id.
    ShipBought = 120,       // b shipyard (depot) id, value = the price
    ShipLeftDepot = 121,    // b shipyard id
    ShipArrived = 122,      // b station id
    ShipDeparted = 123,     // b station id
    ShipEnteredDepot = 124, // b shipyard id
    ShipSold = 125,         // value = what it fetched
    ShipLost = 126,         // b the station it cannot reach
    LockCycle = 127,        // a the lock id, b LockPhase now beginning, c the ship it works for (kNoId)
    ShipHorn = 128,         // a ship: leaving a berth, calling at a lock
};

struct Event {
    WorldId world = kHomeWorld; // the world it is on
    u8 mode = kModeRail;        // which pool a vehicle id in it is from (trains, road vehicles, ships, aircraft)
    u32 tick = 0;
    EventType type = EventType::TrackChanged;
    u32 a = 0;
    u32 b = 0;
    u32 c = 0;
    u32 d = 0;
    i64 value = 0;
};

// ---- World -----------------------------------------------------------------
struct World {
    // ---- state ----
    u64 seed = 0;
    u32 tick = 0; // ticks completed
    Rng rng;
    Calendar cal;
    Map map;
    Pool<Station> stations;
    Pool<Line> lines;
    Pool<Train> trains;
    Pool<Town> towns;
    Pool<Depot> depots;
    Pool<Industry> industries;
    Pool<AirportState> airports; // docs/core/api.md 21: one per airport part
    Pool<Aircraft> aircraft;
    Pool<RoadVehicle> road_vehicles; // docs/core/api.md 20
    std::vector<MotorwayPlan> motorway_plans; // docs/core/api.md 24.6
    std::vector<Lock> locks; // by id (the low end tile's index); docs/core/api.md 22.3
    Pool<Ship> ships;        // docs/core/api.md 22.5
    u8 signalling = 0; // SetRules: 0 trains keep apart by braking distance, 1 station to station is one block
    u8 crashes = 0;    // SetRules a1: 1 trains crash where no signal protects them (docs/mechanics/20-train-crashes.md)
    u8 tier = 0xFF;    // index into Content::tiers (SetTier), 0xFF: none (base prices, Medium's numbers)
    u8 demand_rule = 0; // SetDemand: kDemandAnywhere or kDemandDestinations (docs/core/api.md 19)
    std::vector<LinkCount> link_counts; // units boarded per link, sorted by (from, to, cargo)
    std::vector<UndoRecord> undo; // oldest first; balance::kUndoKeep per company
    u32 undo_seq = 0;             // the newest record's number
    Company companies[kMaxCompanies];
    std::vector<Command> queue; // submitted, not yet applied; ordered by tick, then by arrival

    // ---- content (immutable, shared) ----
    ContentPtr content;

    // ---- derived ----
    TrackGraph graph;
    bool graph_dirty = true;
    u32 commands_done = 0;   // commands executed (not state: neither saved nor hashed); the snapshot shows their effect at once
    Reservations res;
    u32 land_revision = 0;  // bumped when heights, ground, water or objects change
    // While a map is made (the region generator): a placed building leaves the yards round it to one
    // town_yards_settle at the end. Not saved, not hashed; false in a game.
    bool defer_yards = false;
    u32 ships_checked_revision = 0xFFFFFFFFu; // the land_revision the ships' routes were last checked against (ships.cpp)
    u32 track_revision = 0; // bumped when track, bridges, tunnels or stations change
    u32 meta_revision = 0;  // bumped when lines or names change
    std::vector<Event> events;       // appended by step(); the player drains it
    std::vector<Command>* log = nullptr; // when set, every applied command is appended (replays)
    struct RouteScratch {
        std::vector<u32> stamp;
        std::vector<i32> cost;
        std::vector<u32> parent;
        std::vector<u64> heap;
        u32 generation = 0;
    } route;
    // towns.cpp keeps each town's picture of its land here between steps while nothing changes
    // (keyed by the revisions). Not state: a copy of the world starts without it.
    struct TownsCache {
        std::shared_ptr<void> p;
        TownsCache() = default;
        TownsCache(const TownsCache&) {}
        TownsCache& operator=(const TownsCache&) {
            p.reset();
            return *this;
        }
        TownsCache(TownsCache&&) = default;
        TownsCache& operator=(TownsCache&&) = default;
    } towns_cache;
    // The towns' own road bridges (bridge_road_* objects) as road for road vehicles: (tile << 16) | (arms << 8) | level,
    // sorted; rebuilt when land_revision moves (roadveh.cpp).
    struct RoadCache {
        std::vector<u64> bridges;
        u32 revision = 0xFFFFFFFFu;
        // Who stands at which stop place this tick ((tile << 3) | exit, or | 4 in a bay; and the vehicle's slot),
        // sorted; kept up to date as vehicles arrive and leave within the tick (roadveh.cpp).
        std::vector<std::pair<u64, u32>> places;
        u32 places_tick = 0xFFFFFFFFu;
        u64 searches = 0, states = 0, failed = 0; // route searches so far, the states they looked at, those that found none (a measure)
        u64 nets_built = 0, road_changes = 0;    // (measures too)
        u64 states_at_tick = 0;                   // `states` when this tick began: the tick's search budget (roadveh.cpp)
        bool curves_dirty = false;                // the road curves wait to be walked again (at most once a tick for the towns' growth)
        u32 curves_tick = 0xFFFFFFFFu;
        // Which road network each road tile belongs to ((tile, network) sorted), so that a way that cannot exist is not
        // searched for; made again after a road change once a search finds no way (roadveh.cpp).
        std::vector<std::pair<u32, u32>> nets;
        bool nets_dirty = true;
        std::vector<u32> nets_road_tiles;      // the road tiles as last found, and the chunks' versions then
        std::vector<u64> nets_chunk_versions;
        // The guide for long searches (roadveh.cpp): the roads between tile chunks, in two layers (0 roads, 1 motorways).
        // A pure function of the map, refreshed when a search finds the map written since; `guide_gen` moves only when
        // what it holds changes (its searches' distances are kept by it).
        std::vector<u16> guide_edges;  // 4 per chunk: the best speed (mm/s, 0 none) to the chunk east (roads, motorways), south (roads, motorways)
        std::vector<u8> guide_meet;    // per chunk: its motorway meets its roads (a motorway's end on a road)
        std::vector<u64> guide_vers;   // per chunk: its version when last read
        std::vector<u32> guide_jumps;  // bridges and slip links: (from node, to node, length mm, speed mm/s) both ways, sorted
        u64 guide_gen = 0, guide_seen = ~0ull; // its generation; Map::write_version when last refreshed
        u32 guide_tick = 0xFFFFFFFFu;          // the tick it was last brought up to the map
        struct GuideDistances {        // the searches' distances from their goals (derived, never copied)
            std::shared_ptr<void> p;
            GuideDistances() = default;
            GuideDistances(const GuideDistances&) {}
            GuideDistances& operator=(const GuideDistances&) {
                p.reset();
                return *this;
            }
            GuideDistances(GuideDistances&&) = default;
            GuideDistances& operator=(GuideDistances&&) = default;
        } guide_dist;
    } road_cache;
    // close_month's upkeep, per tile chunk and company, kept while the chunk's version stays
    // (Map::chunk_version): a month's end reads only the chunks written since (docs/core/api.md 21.5).
    struct UpkeepCache {
        std::vector<u64> version; // per chunk: the version the sums are of, + 1 (0: none)
        std::vector<i64> sums;    // per chunk, kMaxCompanies each
    } upkeep_cache;
    // The towns' yearly paving of country roads: per tile chunk, the lowest road surface of each
    // class, kept while the chunk's version stays (towns.cpp pave_country).
    struct RoadSurfaceCache {
        std::vector<u64> version; // + 1 (0: none)
        std::vector<u8> lowest;   // per chunk, 8 classes; 0xFF no road of that class
        std::vector<u32> roads;   // per chunk, its road tiles
    } road_surface_cache;
    // demand.cpp's line graph and route searches (derived; rebuilt when its inputs change).
    struct DemandCache {
        std::shared_ptr<void> p;
        DemandCache() = default;
        DemandCache(const DemandCache&) {}
        DemandCache& operator=(const DemandCache&) {
            p.reset();
            return *this;
        }
        DemandCache(DemandCache&&) = default;
        DemandCache& operator=(DemandCache&&) = default;
    } demand_cache;

    // ---- lifecycle ----
    void init(ContentPtr content_in, i32 width, i32 height, i32 base_level, u64 seed_in);
    void rebuild_derived(); // after loading or editing state directly

    // ---- running ----
    void submit(const Command& c); // applies at tick max(c.tick, current tick)
    void step();                   // one tick: due commands, then each world (towns, industries, trains), then the calendar
    void step_world();             // one world's part of a tick
    CmdResult validate(const Command& c) const; // what execute() would return, without changing anything
    CmdResult execute(const Command& c);        // apply now (map loading, tools, and step() itself)
    // Everything the command would build or remove, its price, and every problem with its
    // place. Changes nothing. execute() applies exactly this.
    Plan plan(const Command& c) const;

    // ---- snapshots and hashing ----
    void save(Writer& w) const;                                   // the canonical state stream
    void save_snapshot(std::vector<u8>& out) const;               // header + state, compressed (wb/compress.h)
    void save_snapshot_raw(std::vector<u8>& out) const;           // the same uncompressed
    bool load_snapshot(const u8* data, std::size_t n, ContentPtr content_in, std::string* err);
    u64 hash() const;

    // ---- queries ----
    void station_runs(const Station& st, std::vector<PlatformRun>& out) const;
    const TrackGraph& track_graph(); // rebuilds if needed
    TrainSpec make_spec(const std::vector<u16>& vehicles) const;
    u32 economy_month() const { return tick / 3000; } // balance::kMonthTicks
    int era() const { return content != nullptr ? content->era_at(cal.year) : -1; } // the calendar's era
    const TierRules* tier_rules() const { return content != nullptr && tier < content->tiers.size() ? &content->tiers[tier] : nullptr; }
};

// What a train would fetch if it were sold now: what it cost if it has never left the depot it
// was bought in, else that falling in a straight line to a tenth over balance::kDesignLifeYears.
i64 train_value(const World& w, const Train& t);

// Height of the track, in mm, `off` mm into a path step of length `len`.
i32 path_height_mm(const Map& map, const PathStep& step, i32 off);

// What a town would have now without the player: the county's trend from its size when the
// calendar first reached it (docs/core/api.md 17.5). Its target is this times its fortune.
u32 town_trend_population(const World& w, const Town& t);

// Start in any year (docs/core/api.md 17.6): the towns, their roads and buildings, run forward
// from the calendar's year to 1 January of `to_year` by the rules of 17.5, without trains. Every
// town is served at `service_per_mille` (-1: nobody serves them, so they follow the county's
// curve; Madderbridge's 1,200 in 1905 becomes about 45,000 by 2050 on a 512 county). Sites still
// going up at the end are finished. The tick count and the pace are what they were; the calendar
// stands at to_year. Deterministic, and fast: 1905 to 2050 on a 512 county in seconds.
void advance_towns(World& w, i32 to_year, i32 service_per_mille = -1);
// The towns' yards (Tile::yard) everywhere, and the old field boundaries inside them cleared
// (hedges, field walls and gates with lawn, paving or a parking court on both sides). Map makers
// call it before writing a map; advance_towns calls it at the end (docs/core/api.md 17.5).
// Returns how many boundaries it took away.
u32 town_yards_settle(World& w);

// The tick a building site will be finished (its new building standing, or the land cleared), as
// its stages are planned now (docs/core/api.md 17.5).
u32 site_finishes(const World& w, const Site& s);

// Industries through time (core/src/industries.cpp, docs/core/api.md 15.7): whether a site keeps a
// type's placement rule, and a primary output's level (units a month before the era curve).
bool industry_site_ok(const World& w, u16 type, i32 x, i32 y);
// The one thing to say about an industry (IndustryWhy), and the cargo it is about (-1: none).
u8 industry_why(const World& w, const Industry& ind, i32& cargo);
// Per mille of a primary output carried over the last three months, -1 when none was made.
i32 industry_share3(const IndustryCargo& ic);
// A map generator's starting industries for the cargo web (docs/mechanics/09-industries.md 7.6):
// each type with a density that is open in `year` and not in `skip`, up to its target count, at
// keyed sites that keep its placement rule (a works searched for round the makers of its first
// input), where `free(x, y)` says a tile may take an industry (and a tile round it). Returns how
// many it placed.
using TileFree = bool (*)(const void* ctx, i32 x, i32 y);
i32 industries_place_start(World& w, i32 year, u64 seed, TileFree free, const void* ctx, const std::vector<std::string>& skip);
// Once an economy month (the economy calls it as the month's books close; tests may too).
void industries_month(World& w);
i32 industry_level_of(const Industry& ind, const IndustryType& it, int cargo);

} // namespace wb
