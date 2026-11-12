// The world: all game state, plus the caches derived from it.
//
// State changes only inside World::step() and World::execute(). Everything in
// the "state" part is saved, loaded and hashed field by field; everything in
// the "derived" part can be rebuilt from state and is never saved or hashed.
#pragma once

#include <string>
#include <vector>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/map.h"
#include "wb/pool.h"
#include "wb/rng.h"
#include "wb/track.h"
#include "wb/types.h"

namespace wb {

constexpr u32 kSnapshotVersion = 1;
constexpr int kMaxCompanies = 8;

// ---- Calendar --------------------------------------------------------------
// Calendar time (the date, the season) runs at its own pace, separate from
// economy time (the tick counter). A calendar year has 365 days.
constexpr i32 kDaysPerYear = 365;
constexpr u32 kDefaultTicksPerYear = 20 * 60 * kTicksPerSecond; // 20 minutes at normal speed
// Economy time is fixed: it never changes with the calendar pace.
constexpr u32 kEconomyDayTicks = 2 * kTicksPerSecond;
constexpr u32 kEconomyMonthDays = 30;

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

// ---- Stations, lines, trains -------------------------------------------------
struct Station {
    std::string name;
    u8 owner = 0;
    std::vector<u32> tiles; // station track tiles, ascending tile index
};

// A maximal row of station tiles along their track.
struct PlatformRun {
    u32 first_tile = 0; // lowest tile index (the south or west end)
    u8 axis = kAxisNone;
    i32 tiles = 0;
};

struct LineStop {
    u32 station = kNoId;
    u16 platform = 0;   // 0 any track, n = the n-th track of the station (in tile index order)
    u32 dwell_ticks = 0;
};

struct Line {
    std::string name;
    u8 owner = 0;
    i32 speed_limit_mm_s = 0; // 0 = none
    std::vector<LineStop> stops;
};

enum class TrainState : u8 {
    Limbo = 0,    // not on the map yet
    Idle = 1,     // on the track without a line to run
    Running = 2,  // accelerating or holding speed
    Braking = 3,  // slowing for a stop, a curve or a train ahead
    Dwelling = 4, // standing at a platform
    Starting = 5, // pulling away from a stand
    Blocked = 6,  // standing because the track ahead is taken
    NoRoute = 7   // standing because the next stop cannot be reached
};

// One planned leg: the path leads to a stop at a platform.
struct Leg {
    u16 stop = 0;       // index into the line's stops
    u32 run_first = 0;  // path index of the first platform piece
    u32 run_last = 0;   // path index of the last platform piece
    u32 stop_idx = 0;   // where the head stops: path index ...
    i32 stop_off = 0;   // ... and offset in mm
};

// Consist totals, derived from the vehicle list.
struct TrainSpec {
    i32 length_mm = 0;
    i64 mass_kg = 0;
    i64 power_w = 0;
    i64 tractive_n = 0;
    i32 max_speed_mm_s = 0;
    i32 brake_mm_s2 = 0;
};

struct Train {
    u8 owner = 0;
    TrainState state = TrainState::Limbo;
    u32 line = kNoId;
    std::vector<u16> vehicles; // vehicle type indices, front first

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
    u32 last_station = kNoId; // station of the platform the train stands at or last left
    u32 dwell_left = 0;
    u32 retry_in = 0;      // ticks until the next attempt to find a route

    TrainSpec spec;        // derived
};

struct Company {
    std::string name;
    i64 money = 0;
    bool active = false;
    bool unlimited = false; // sandbox: nothing costs anything
};

// ---- Events (output only, never read by the simulation) ----------------------
enum class EventType : u8 {
    TrainDeparted = 1, // a train id, b station id
    TrainArrived = 2,  // a train id, b station id
    TrainWhistle = 3,  // a train id, b 0 = about to depart
    TrackChanged = 4,  // track, bridges, tunnels or stations were edited
    LandChanged = 5,   // heights, ground, water or objects were edited
};

struct Event {
    u32 tick = 0;
    EventType type = EventType::TrackChanged;
    u32 a = 0;
    u32 b = 0;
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
    Company companies[kMaxCompanies];
    std::vector<Command> queue; // submitted, not yet applied; ordered by tick, then by arrival

    // ---- content (immutable, shared) ----
    ContentPtr content;

    // ---- derived ----
    TrackGraph graph;
    bool graph_dirty = true;
    Reservations res;
    u32 land_revision = 0;  // bumped when heights, ground, water or objects change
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

    // ---- lifecycle ----
    void init(ContentPtr content_in, i32 width, i32 height, i32 base_level, u64 seed_in);
    void rebuild_derived(); // after loading or editing state directly

    // ---- running ----
    void submit(const Command& c); // applies at tick max(c.tick, current tick)
    void step();                   // one tick: due commands, trains, calendar
    CmdResult validate(const Command& c) const; // what execute() would return, without changing anything
    CmdResult execute(const Command& c);        // apply now (map loading, tools, and step() itself)

    // ---- snapshots and hashing ----
    void save(Writer& w) const;                                   // the canonical state stream
    void save_snapshot(std::vector<u8>& out) const;               // header + state
    bool load_snapshot(const u8* data, std::size_t n, ContentPtr content_in, std::string* err);
    u64 hash() const;

    // ---- queries ----
    void station_runs(const Station& st, std::vector<PlatformRun>& out) const;
    const TrackGraph& track_graph(); // rebuilds if needed
    TrainSpec make_spec(const std::vector<u16>& vehicles) const;
};

// Height of the track, in mm, `off` mm into a path step of length `len`.
i32 path_height_mm(const Map& map, const PathStep& step, i32 off);

} // namespace wb
