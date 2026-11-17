// Commands: the only way game state changes. A command is a plain value that
// names the tick it applies on and the company that issued it. It can be
// validated without being executed (cost, or the reason it would fail).
#pragma once

#include <string_view>
#include <vector>

#include "wb/track_curve.h"
#include "wb/types.h"

namespace wb {

enum class CmdType : u8 {
    Nop = 0,
    // Land
    Terraform = 1,       // a0 corner x, a1 corner y, a2 delta (+1 or -1). Neighbours follow to keep the slope rule.
    SetGround = 2,       // a0..a3 tile rectangle x0 y0 x1 y1 (inclusive), a4 Ground, a5 ground_var
    SetWater = 3,        // a0..a3 tile rectangle, a4 water level
    SetForest = 4,       // a0..a3 tile rectangle, a4 object type index of the tree (or -1 to clear), a5 density 0..255
    PlaceObject = 5,     // a0 object type index, a1 x mm, a2 y mm, a3 rotation (quarter turns), a4 variant seed
    RemoveObject = 6,    // a0 object id
    // Track
    BuildTrack = 7,      // a0 x, a1 y, a2 piece mask (bit 1 << Piece)
    RemoveTrack = 8,     // a0 x, a1 y, a2 piece mask
    BuildBridge = 9,     // a0 x0, a1 y0, a2 x1, a3 y1 (a straight row of tiles), a4 deck level,
                         // a5 Axis (only needed for a single tile, where the row has no direction)
    RemoveBridge = 10,   // a0 x0, a1 y0, a2 x1, a3 y1
    BuildTunnel = 11,    // a0 x0, a1 y0, a2 x1, a3 y1, a4 track level, a5 Axis (single tile only)
    RemoveTunnel = 12,   // a0 x0, a1 y0, a2 x1, a3 y1
    BuildStation = 13,   // a0 x, a1 y (first tile), a2 Axis, a3 length in tiles, a4 platform flags
                         // (kTilePlatformA | kTilePlatformB), a5 station id to extend or -1 for a new one
    RemoveStation = 14,  // a0..a3 tile rectangle: those tiles stop being station tiles
    // Lines and trains
    CreateLine = 15,     // result id = line
    DeleteLine = 16,     // a0 line
    LineAddStop = 17,    // a0 line, a1 station, a2 platform (0 any, n = the n-th track of the station), a3 dwell ticks
    LineClearStops = 18, // a0 line
    LineSetSpeed = 19,   // a0 line, a1 speed limit in mm/s (0 = none)
    CreateTrain = 20,    // a0 line or -1; result id = train
    TrainAddVehicle = 21,// a0 train, a1 vehicle type index (appended at the rear; only before placing)
    PlaceTrain = 22,     // a0 train, a1 x, a2 y, a3 (layer << 4) | (piece << 1) | direction, a4 head offset mm
    RemoveTrain = 23,    // a0 train
    TrainSetLine = 24,   // a0 train, a1 line or -1
    // World
    SetCalendarPace = 25,// a0 ticks per calendar year (0 freezes the calendar)
    SetCalendarDate = 26,// a0 year, a1 day of the year (0..364)
    SetName = 27,        // a0 kind (0 map, 1 station, 2 line, 3 company, 4 town, 5 depot), a1 id; text = the name
    // Building a railway (slice 1). Some carry a list in Command::ext; make them with the
    // tools in wb/tool.h or the factories below.
    LayTrack = 28,       // ext: TrackItems (4 integers each). Every piece with its tile, layer and level:
                         // the command chooses nothing, so what is built is what the plan showed.
                         // a0: how many big curves (TrackCurve, 4 integers each) follow the items in ext.
    LiftTrack = 29,      // ext: TrackItems. Removes those pieces; a layer left empty loses its formation.
    BuildPlatform = 30,  // a0 x, a1 y (first tile), a2 Axis, a3 length in tiles (the run goes east or north),
                         // a4 level, a5 station id to join or -1. Lays the track where there is none.
    BuildDepot = 31,     // a0 x, a1 y, a2 Edge the track leaves by, a3 level. Result id = depot.
    RemoveDepot = 32,    // a0 depot
    CreateTown = 33,     // a0 centre tile x, a1 y; text = the name. Result id = town. (Map making.)
    LineSetConsist = 34, // a0 line; ext: vehicle type indices, front first. What BuyTrain builds.
    BuyTrain = 35,       // a0 line, a1 depot. Builds the line's consist in the depot; it leaves when the
                         // way is clear. Result id = train.
    SetRules = 36,       // a0 signalling: 0 = trains keep apart by braking distance (the M1 diorama),
                         // 1 = the track between stopping places is one block (new games). (Map making.)
    SetSignals = 37,     // ext: 3 numbers per piece: x, y, layer | piece << 4 | directions << 8, where
                         // directions is what the piece shall have afterwards: bit 0 a signal for
                         // direction 0 (A to B), bit 1 for direction 1; 0 removes them. See SignalItem.
    ShapeLand = 38,      // a0 corner x, a1 corner y, a2 +1 raise | -1 lower, a3 size: 0 = that corner, n = the
                         // square of (n + 1) x (n + 1) corners from it. Land under track may move as far as
                         // the track's bank or cutting allows.
    Undo = 39,           // a0 the sequence number of the record to undo, or -1 = the company's newest
    SendToDepot = 40,    // a0 train, a1 depot, or -1 = the one it reaches soonest. It runs there, goes in and stays.
                         // TrainSetLine sends it out again (or cancels the trip).
    SellTrain = 41,      // a0 train, in a depot. Result cost = minus what it fetches.
    PlaceIndustry = 42,  // a0 type (index into Content::industries), a1 x, a2 y: its south-west tile. (Map making.)
    SendBack = 44,       // a0 train, standing: it turns round and runs back to the nearest earlier stop it can
                         // reach, and goes on with its line from there. The way out of a deadlock.
    Recall = 45,         // a0 train: lifted off the track into the company's nearest depot at once, stopped.
                         // Costs the tier's recall fee (a share of its value). For a stranded train.
    SetTier = 43,        // a0 index into Content::tiers: the difficulty the game is played at. (Game setup.) At
                         // tick 0, before anything is spent, it also gives every company the tier's start money.
    SetRoad = 46,        // a0 x, a1 y, a2 class (0 removes), a3 edges (S 1 E 2 N 4 W 8), a4 surface. (Map making.)
    PlanRoad = 47,       // a0 town, a1 x, a2 y, a3 class, a4 edges, a5 the population it opens at. (Map making.)
    PlanBlock = 48,      // a0 town, a1 x0, a2 y0, a3 x1, a4 y1, a5 PlotKind. (Map making.)
    PlanReserve = 49,    // a0 town, a1 x0, a2 y0, a3 x1, a4 y1, a5 ReserveKind. (Map making.)
    SetRail = 50,        // ext: 3 numbers per tile: x, y, layer | kind << 4. Upgrades (or takes back) the track of a
                         // tile in place: wires, relaying for high speed, a guideway. See RailItem.
    TurnTrain = 58,      // a0 train: it brakes to a stand, changes ends and runs the other way, to its current stop if
                         // track leads there that way, else to the first of its line's stops that it can reach
                         // (docs/mechanics/03, "Turning round"). Refused in a depot, wrecked, or already turning
    // Aircraft and airports (docs/core/api.md 21): 140..159.
    BuildAirport = 140,  // a0 x, a1 y (south-west tile of the footprint), a2 rotation 0..3, a3 layout (index into
                         // Content::airports), a4 station: -1 join one within reach, -2 a new one, or its id
    RemoveAirport = 141, // a0 station
    BuyAircraft = 142,   // a0 line, a1 station (whose hangar it is bought into). Result id = aircraft.
    SellAircraft = 143,  // a0 aircraft: in a hangar or at a stand. Result cost = minus what it fetches.
    AircraftToHangar = 144, // a0 aircraft: it stops at its next stand and stays there
    AircraftSetLine = 145,  // a0 aircraft, a1 line: it serves that line (from where it is)
    // Night 3, roads and stations (core 1, numbers 60-79; docs/core/api.md 20.2). Factories in wb/road.h.
    BuildRoad = 60,      // a0 class, a1 surface (-1 the era's); ext: x, y, arms (S 1 E 2 N 4 W 8) per tile
    RemoveRoad = 61,     // ext: x, y, arms per tile: the company's own arms taken away
    BuildRoadStop = 62,  // a0 x, a1 y, a2 StationPartKind (1..4), a3 rot (a bay's opening), a4 station (-1 join, -2 new)
    RemoveRoadStop = 63, // a0 x, a1 y
    BuildRoadDepot = 64, // a0 x, a1 y, a2 the edge its door faces. Result id = depot
    BuyRoadVehicle = 65, // a0 line, a1 road depot. Result id = road vehicle
    SellRoadVehicle = 66,// a0 road vehicle, in a depot
    RoadVehicleSetLine = 67, // a0 road vehicle, a1 line (-1: none)
    RoadVehicleToDepot = 68, // a0 road vehicle, a1 depot or -1 the nearest
    SetRoadCurve = 69,   // a0 hx, a1 hy (the corner node), a2 heading in (0..7), a3 turn (+1 right, -1 left), a4 radius mm (0 removes the
                         // curve at that corner). A big road curve (docs/core/api.md 24.2); map making, free
    RemoveRoadBridge = 70, // a0 hx, a1 hy: the road bridge with an end at that node goes whole (a fifth of its price back)
    PlanMotorway = 71,   // a0 the year it opens, a1 its generation (-1 the year's), a2 interchanges; ext: x, y (mm) per point, then
                         // hx, hy per interchange. The road authority lays it that year (docs/core/api.md 24.6); map making
    BuildInterchange = 72, // a0 hx, a1 hy: the motorway's centre-line node where a road crosses it (the crossing road's tile column
                           // or row begins there), a2 the motorway's heading (0 N, 2 E, 4 S, 6 W), a3 the slip roads' class (-1: main road).
                           // A diamond: four slip roads to the crossing road beside the corridor and their links (docs/core/api.md 24.6)
    // Core 2, destinations and transfers (docs/core/api.md 19): numbers 80 to 99.
    SetDemand = 80,      // a0 the demand rule: 0 anywhere (slice 1), 1 destinations. (Game setup.)
    // Water (night 3, core 4: docs/core/api.md 22). Numbers 120-139.
    BuildCanal = 120,    // a0 water level; ext: x, y per tile, in order (wb::tool::drag_canal)
    RemoveCanal = 121,   // a0..a3 tile rectangle: the company's canal tiles in it
    BuildLock = 122,     // a0 x, a1 y (the low end tile), a2 Edge towards the high end, a3 length in tiles (3..6). Result id = lock
    RemoveLock = 123,    // a0 lock id
    BuildQuay = 124,     // a0 x, a1 y (first tile), a2 rot (the Edge its front faces), a3 length (1..8), a4 station (-1 near, -2 new, id)
    RemoveQuay = 125,    // a0..a3 tile rectangle
    BuildShipyard = 126, // a0 x, a1 y, a2 rot (the Edge facing the water). Result id = depot
    RemoveShipyard = 127,// a0 depot
    BuyShip = 128,       // a0 line, a1 shipyard (depot). Result id = ship
    SellShip = 129,      // a0 ship (in a shipyard)
    ShipSetLine = 130,   // a0 ship, a1 line or -1
    ShipToDepot = 131,   // a0 ship, a1 shipyard or -1 (the nearest)
    Count = 160
};

struct Command {
    u32 tick = 0;      // the tick this command applies on (0 = as soon as possible)
    u8 company = 0;
    WorldId world = kHomeWorld; // the world it acts on
    CmdType type = CmdType::Nop;
    i32 a[6] = {0, 0, 0, 0, 0, 0};
    char text[32] = {}; // zero-terminated, only used by SetName and CreateTown
    std::vector<i32> ext; // a list, for the commands that say so
};

// One piece of a SetSignals command: the signals the piece shall have afterwards.
struct SignalItem {
    i32 x = 0;
    i32 y = 0;
    u8 layer = 0;      // Layer
    u8 piece = 0;      // Piece
    u8 directions = 0; // bit 0: a signal facing trains that run A to B; bit 1: B to A; 0: none
};

// One piece of a LayTrack or LiftTrack command.
struct TrackItem {
    i32 x = 0;          // tile
    i32 y = 0;
    u8 layer = 0;       // Layer: 0 surface, 1 bridge, 2 tunnel
    u8 piece = 0;       // Piece
    u8 formation = 1;   // surface: Formation (flat, or rising to a side). Ignored on other layers and by LiftTrack.
    i8 level = 0;       // surface: the formation's low level. Bridge: deck level. Tunnel: track level.
    u8 bridge_kind = 0; // bridge: index into Content::bridges
    u8 rail = 0;        // LayTrack: kRailPlain for ordinary track, kRailMaglev for a guideway
    // LayTrack, BuildPlatform (docs/mechanics/19 4.5): the company's own surface track on this tile is
    // relaid on this formation (all its pieces; `piece` is added if it is not there). For a station on
    // track that climbs, a branch from a climbing tile, and the ramps either side.
    bool relay = false;
    // LayTrack (docs/core/api.md 25.6): signals placed on this piece with it: bit 0 for direction 0 of the
    // piece (A to B), bit 1 for direction 1 (a pair: the track stays two-way). Not on a turnout or crossing.
    u8 signals = 0;
};

// One tile layer of a SetRail command: the rail kind its track shall have.
struct RailItem {
    i32 x = 0;
    i32 y = 0;
    u8 layer = 0; // Layer
    u8 kind = 0;  // RailKind
};

enum class Err : u16 {
    Ok = 0,
    UnknownCommand,
    BadArgument,
    OutOfMap,
    NeedsFlatLand,
    SlopeNotAllowed,   // track needs level land, or a one-level ramp along a straight piece
    HeightLimit,
    ObjectInTheWay,
    TrackInTheWay,
    WaterInTheWay,
    StationInTheWay,
    TrainInTheWay,
    AlreadyBuilt,
    NothingThere,
    NotOwner,
    NoClearance,       // a bridge needs room above what it crosses
    NoCover,           // a tunnel needs ground above it
    NotAligned,
    NotStraight,
    UnknownType,
    NoSuchEntity,
    NotEnoughMoney,
    TrackTooShort,
    TrainNotReady,
    TooMany,
    // Slice 1. n1 and n2 are the numbers PlanProblem carries for the sentence.
    GroundTooLow,      // n1 = metres the ground is below the track (an embankment can be 3 m)
    GroundTooHigh,     // n1 = metres the ground is above the track (a cutting can be 6 m)
    GroundUneven,      // neither bank, bridge nor tunnel fits this tile
    NeedsLevelTrack,   // a junction, a diagonal, a platform or a depot on climbing track
    FormationDiffers,  // the tile is already built on at another level (n1 = that level)
    BridgeTooHigh,     // n1 = the height here, n2 = the tallest this kind stands
    BridgeNeedsStraight, // track must run straight on from a bridge for its abutment (n1 = tiles)
    BankInWater,       // a bank must stand a metre clear of the water (n1 = water level)
    NoConsist,         // the line has no consist to build
    NoPower,           // the consist has no engine
    NotConnected,      // no track leads there
    LineIncomplete,    // a line needs two stops
    SignalOnJunction,  // no signal stands on a piece of a turnout or a crossing
    NothingToUndo,     // there is no such undo record
    UndoChanged,       // it cannot be undone: something was changed here afterwards
    LineCallsHere,     // a line still calls at the station that would go
    NotOnSale,         // n1 = the year it comes on sale (or 0 when it has been withdrawn): not in this year
    RailKindDiffers,   // a maglev guideway and ordinary track cannot share a tile layer
    SpanTooLong,       // an elevated guideway's beams need a pylon at least every n1 m (n2 = the span here, m)
    NoPylonHere,       // a guideway pylon cannot stand on this tile (a road, track, a building, or too tall: n1 = its height)
    CurveTooTight,     // a guideway turns only on big curves of at least n1 m radius (docs/core/api.md 8.1)
    CurveOffTrack,     // a big curve's staircase of pieces is not all there (n1 the radius in m)
    CurveInTheWay,     // other track on a big curve's tiles, or joining it at its ends other than straight on, or ending against it
    RoadInTheWay,      // a road is here (track crosses one only straight across, on level ground)
    // Night 3, roads and stations (docs/core/api.md 20).
    ModeMismatch,      // vehicles of another mode: a line's consist is all of one mode, and a road line's is one vehicle
    NotARoad,          // a drive-through stop stands on a straight road
    RoadJunction,      // ... not on a junction, a bend or a dead end
    NoRoadAccess,      // a bay or a road depot must open onto a road
    NoStopForCargo,    // n1 = the line stop whose station has no part for this vehicle's cargo
    TooSteep,          // a road climbs at most n1 m across a tile (n2 = the climb here)
    RoadNotOwned,      // a town's road (or another company's) cannot be removed
    VehicleInTheWay,   // a road vehicle stands there
    // Water (core 4)
    CanalLandTooHigh,  // n1 = metres the land stands above the canal's copings (n2 = the most a cutting takes)
    CanalLandTooLow,   // n1 = metres the land lies below the copings (n2 = the most a bank makes up)
    WaterLevelDiffers, // n1 = the water's level here, n2 = the canal's
    LockNoWaterBelow,  // no open water or canal beyond the lock's low end
    LockNoWaterAbove,  // ... beyond its high end
    LockRiseTooHigh,   // n1 = the rise, n2 = the most a lock lifts
    LockRiseNone,      // n1 = the rise (0 or less): the water is not higher at the high end
    QuayNoWater,       // no open water in front of the quay tile
    QuayTooHigh,       // n1 = metres the quay would stand over the water (n2 the most)
    ShipTooBig,        // n1 = the ship's length in m, n2 its beam in m: a canal or lock on the way is too small
    ShipTooDeep,       // n1 = the water class it needs (2 river, 3 sea)
    NoWaterRoute,      // no water leads there
    ShipInTheWay,      // a ship is on this tile
    NotAShipyard,      // ships are bought at a shipyard
    NotImplemented,
    // Aircraft and airports (docs/core/api.md 21)
    AirportTooSteep,   // n1 = metres the land would have to move (12 at most)
    TownRefusesNoise,  // n1 = the town (id), n2 = how many of its houses lie under the noise footprint
    RunwayTooShort,    // n1 = the station (id) whose runway is too short, n2 = the tiles the aircraft needs
    AirportsTooClose,  // an air line's stops must be 2 km apart
    AircraftUsingIt,   // an aircraft is on the airport or bound for it
    NotAnAirport,      // the station has no airport
    // Building over relief (docs/mechanics/19)
    ClimbTooSteep,     // n1 = metres between the ends asked for, n2 = the most this route can climb at its gradient
    // Motorways (docs/core/api.md 24.6)
    MotorwayInTheWay,  // a motorway's corridor: only a bridge crosses it
    MotorwayJunction,  // a motorway has no junctions on the level (interchanges only), and no kinks (curves of 400 m or more)
    // Stations that line up (docs/core/api.md 25.12)
    PlatformNotStraight, // platforms run north-south or east-west (a diagonal, a bend or points here)
    PlatformOnCurve,     // a big curve's tiles: a platform stands on straight track clear of the curve
    // Night 5, deterministic building (docs/mechanics/02): only commands that carry the player's rules
    KinkTooClose,        // two 45 degree kinks closer than n1 pieces (n2 = 1: they turn the same way, a corner)
    RoadNeedsBridge,     // the line crosses a road: no room to bridge it or tunnel under it here (n1 = metres of approach a bridge needs each side)
    // Turning round (docs/mechanics/03)
    CannotTurn,          // the train is in a depot, a wreck, already changing ends or still coming out of its depot
    OneWayBehind,        // a signal behind it lets trains pass one way only, towards it (x, y its tile)
    // Road layout rules (docs/mechanics/14 section 9)
    RoadSquare,          // four road tiles in a 2 x 2: they would draw as a paved square
    RoadJunctionsTouch,  // two junctions joined arm to arm
    RoadJunctionBend,    // a junction's arm bends (or turns 45 degrees) at once: it runs straight on for a tile first
    Count
};

const char* err_text(Err e);
const char* cmd_name(CmdType t);
bool cmd_from_name(std::string_view name, CmdType& out);

struct CmdResult {
    Err err = Err::Ok;
    i64 cost = 0;      // what executing costs (or would cost); negative is income
    u32 id = kNoId;    // entity created, when there is one
    i32 x = -1;        // where it failed, when that is a place
    i32 y = -1;
    bool ok() const { return err == Err::Ok; }
};

// ---- Factories: the readable way to make commands ----------------------------
namespace cmd {

inline Command make(CmdType t, i32 a0 = 0, i32 a1 = 0, i32 a2 = 0, i32 a3 = 0, i32 a4 = 0, i32 a5 = 0) {
    Command c;
    c.type = t;
    c.a[0] = a0; c.a[1] = a1; c.a[2] = a2; c.a[3] = a3; c.a[4] = a4; c.a[5] = a5;
    return c;
}
inline Command terraform(i32 cx, i32 cy, i32 delta) { return make(CmdType::Terraform, cx, cy, delta); }
inline Command set_ground(i32 x0, i32 y0, i32 x1, i32 y1, i32 ground, i32 var) { return make(CmdType::SetGround, x0, y0, x1, y1, ground, var); }
inline Command set_water(i32 x0, i32 y0, i32 x1, i32 y1, i32 level) { return make(CmdType::SetWater, x0, y0, x1, y1, level); }
inline Command set_forest(i32 x0, i32 y0, i32 x1, i32 y1, i32 type, i32 density) { return make(CmdType::SetForest, x0, y0, x1, y1, type, density); }
// rot: quarter turns 0..3. fine: 0..63 sixty-fourths of a quarter turn more (free-standing objects only).
inline Command place_object(i32 type, i32 x_mm, i32 y_mm, i32 rot, i32 variant, i32 fine = 0) { return make(CmdType::PlaceObject, type, x_mm, y_mm, rot, variant, fine); }
inline Command remove_object(u32 id) { return make(CmdType::RemoveObject, static_cast<i32>(id)); }
inline Command build_track(i32 x, i32 y, i32 piece_mask) { return make(CmdType::BuildTrack, x, y, piece_mask); }
inline Command remove_track(i32 x, i32 y, i32 piece_mask) { return make(CmdType::RemoveTrack, x, y, piece_mask); }
inline Command build_bridge(i32 x0, i32 y0, i32 x1, i32 y1, i32 level, i32 axis = 0) { return make(CmdType::BuildBridge, x0, y0, x1, y1, level, axis); }
inline Command remove_bridge(i32 x0, i32 y0, i32 x1, i32 y1) { return make(CmdType::RemoveBridge, x0, y0, x1, y1); }
inline Command build_tunnel(i32 x0, i32 y0, i32 x1, i32 y1, i32 level, i32 axis = 0) { return make(CmdType::BuildTunnel, x0, y0, x1, y1, level, axis); }
inline Command remove_tunnel(i32 x0, i32 y0, i32 x1, i32 y1) { return make(CmdType::RemoveTunnel, x0, y0, x1, y1); }
inline Command build_station(i32 x, i32 y, i32 axis, i32 length, i32 platforms, u32 station = kNoId) {
    return make(CmdType::BuildStation, x, y, axis, length, platforms, static_cast<i32>(station));
}
inline Command remove_station(i32 x0, i32 y0, i32 x1, i32 y1) { return make(CmdType::RemoveStation, x0, y0, x1, y1); }
inline Command create_line() { return make(CmdType::CreateLine); }
inline Command delete_line(u32 line) { return make(CmdType::DeleteLine, static_cast<i32>(line)); }
inline Command line_add_stop(u32 line, u32 station, i32 platform, i32 dwell_ticks) {
    return make(CmdType::LineAddStop, static_cast<i32>(line), static_cast<i32>(station), platform, dwell_ticks);
}
inline Command line_clear_stops(u32 line) { return make(CmdType::LineClearStops, static_cast<i32>(line)); }
inline Command line_set_speed(u32 line, i32 mm_s) { return make(CmdType::LineSetSpeed, static_cast<i32>(line), mm_s); }
inline Command create_train(u32 line = kNoId) { return make(CmdType::CreateTrain, static_cast<i32>(line)); }
inline Command train_add_vehicle(u32 train, i32 vehicle_type) { return make(CmdType::TrainAddVehicle, static_cast<i32>(train), vehicle_type); }
inline Command place_train(u32 train, i32 x, i32 y, i32 layer, i32 piece, i32 dir, i32 offset_mm) {
    return make(CmdType::PlaceTrain, static_cast<i32>(train), x, y, (layer << 4) | (piece << 1) | (dir & 1), offset_mm);
}
inline Command remove_train(u32 train) { return make(CmdType::RemoveTrain, static_cast<i32>(train)); }
inline Command train_set_line(u32 train, u32 line) { return make(CmdType::TrainSetLine, static_cast<i32>(train), static_cast<i32>(line)); }
inline Command set_calendar_pace(i32 ticks_per_year) { return make(CmdType::SetCalendarPace, ticks_per_year); }
inline Command set_calendar_date(i32 year, i32 day_of_year) { return make(CmdType::SetCalendarDate, year, day_of_year); }
inline Command set_name(i32 kind, u32 id, std::string_view name) {
    Command c = make(CmdType::SetName, kind, static_cast<i32>(id));
    std::size_t n = name.size() < sizeof(c.text) - 1 ? name.size() : sizeof(c.text) - 1;
    for (std::size_t i = 0; i < n; ++i) c.text[i] = name[i];
    return c;
}


// ---- Slice 1 ----------------------------------------------------------------
// a[1], a[2]: the far end's wanted level + 1 and the climb the route has (ClimbTooSteep); a[3]: the line's own
// item count when relay items follow; a[4] bit 0: buy and clear the town's buildings on its tiles
// (docs/core/api.md 25). The tools set them.
Command lay_track(const std::vector<TrackItem>& items, const std::vector<TrackCurve>& curves = {});
Command lift_track(const std::vector<TrackItem>& items);
// layer kLayerGuide (3): a platform up on an elevated guideway at `level` (docs/core/api.md 17.8);
// it travels in the axis argument (axis | layer << 4).
inline Command build_platform(i32 x, i32 y, i32 axis, i32 length, i32 level, u32 station = kNoId, i32 layer = 0) {
    return make(CmdType::BuildPlatform, x, y, axis | (layer << 4), length, level, static_cast<i32>(station));
}
// The same with track relaid first (TrackItem::relay; docs/mechanics/19 4.4): the platform tiles' track
// levelled and the ramps either side re-profiled, in one command (tool::platform makes it).
Command build_platform_relaying(i32 x, i32 y, i32 axis, i32 length, i32 level, u32 station, const std::vector<TrackItem>& relay);
inline Command build_depot(i32 x, i32 y, i32 entry_edge, i32 level, i32 rail = 0) { return make(CmdType::BuildDepot, x, y, entry_edge, level, rail); }
inline Command remove_depot(u32 depot) { return make(CmdType::RemoveDepot, static_cast<i32>(depot)); }
inline Command create_town(i32 cx, i32 cy, std::string_view name) {
    Command c = set_name(0, 0, name);
    c.type = CmdType::CreateTown;
    c.a[0] = cx;
    c.a[1] = cy;
    return c;
}
inline Command line_set_consist(u32 line, const std::vector<i32>& vehicle_types) {
    Command c = make(CmdType::LineSetConsist, static_cast<i32>(line));
    c.ext = vehicle_types;
    return c;
}
inline Command buy_train(u32 line, u32 depot) { return make(CmdType::BuyTrain, static_cast<i32>(line), static_cast<i32>(depot)); }
// crashes: 0 leaves the rule as it is, 1 off, 2 on (docs/mechanics/20-train-crashes.md).
inline Command set_rules(i32 signalling, i32 crashes = 0) { return make(CmdType::SetRules, signalling, crashes); }
inline Command send_to_depot(u32 train, u32 depot = kNoId) { return make(CmdType::SendToDepot, static_cast<i32>(train), static_cast<i32>(depot)); }
inline Command sell_train(u32 train) { return make(CmdType::SellTrain, static_cast<i32>(train)); }
inline Command place_industry(i32 type, i32 x, i32 y) { return make(CmdType::PlaceIndustry, type, x, y); }
inline Command set_tier(i32 tier) { return make(CmdType::SetTier, tier); }
inline Command set_demand(i32 rule) { return make(CmdType::SetDemand, rule); }
inline Command set_road(i32 x, i32 y, i32 cls, i32 edges, i32 surface) { return make(CmdType::SetRoad, x, y, cls, edges, surface); }
inline Command plan_road(u32 town, i32 x, i32 y, i32 cls, i32 edges, i32 opens_at_population) {
    return make(CmdType::PlanRoad, static_cast<i32>(town), x, y, cls, edges, opens_at_population);
}
inline Command plan_block(u32 town, i32 x0, i32 y0, i32 x1, i32 y1, i32 kind) { return make(CmdType::PlanBlock, static_cast<i32>(town), x0, y0, x1, y1, kind); }
inline Command plan_reserve(u32 town, i32 x0, i32 y0, i32 x1, i32 y1, i32 what) { return make(CmdType::PlanReserve, static_cast<i32>(town), x0, y0, x1, y1, what); }
inline Command send_back(u32 train) { return make(CmdType::SendBack, static_cast<i32>(train)); }
inline Command recall(u32 train) { return make(CmdType::Recall, static_cast<i32>(train)); }
inline Command turn_train(u32 train) { return make(CmdType::TurnTrain, static_cast<i32>(train)); }
inline Command shape_land(i32 corner_x, i32 corner_y, i32 delta, i32 size = 0) { return make(CmdType::ShapeLand, corner_x, corner_y, delta, size); }
inline Command undo(i32 sequence = -1) { return make(CmdType::Undo, sequence); }
// Water (docs/core/api.md 22). Canals come from wb::tool::drag_canal (wb/water.h).
inline Command remove_canal(i32 x0, i32 y0, i32 x1, i32 y1) { return make(CmdType::RemoveCanal, x0, y0, x1, y1); }
inline Command build_lock(i32 x, i32 y, i32 up, i32 length) { return make(CmdType::BuildLock, x, y, up, length); }
inline Command remove_lock(u32 lock) { return make(CmdType::RemoveLock, static_cast<i32>(lock)); }
inline Command build_quay(i32 x, i32 y, i32 rot, i32 length, i32 station = -1) { return make(CmdType::BuildQuay, x, y, rot, length, station); }
inline Command remove_quay(i32 x0, i32 y0, i32 x1, i32 y1) { return make(CmdType::RemoveQuay, x0, y0, x1, y1); }
inline Command build_shipyard(i32 x, i32 y, i32 rot) { return make(CmdType::BuildShipyard, x, y, rot); }
inline Command remove_shipyard(u32 depot) { return make(CmdType::RemoveShipyard, static_cast<i32>(depot)); }
inline Command buy_ship(u32 line, u32 depot) { return make(CmdType::BuyShip, static_cast<i32>(line), static_cast<i32>(depot)); }
inline Command sell_ship(u32 ship) { return make(CmdType::SellShip, static_cast<i32>(ship)); }
inline Command ship_set_line(u32 ship, i32 line) { return make(CmdType::ShipSetLine, static_cast<i32>(ship), line); }
inline Command ship_to_depot(u32 ship, i32 depot = -1) { return make(CmdType::ShipToDepot, static_cast<i32>(ship), depot); }
Command set_signals(const std::vector<SignalItem>& items);
Command set_rail(const std::vector<RailItem>& items);
// One piece: directions 1 = a signal for trains running A to B (south to north, west to east, ...),
// 2 = B to A, 3 = both (a two-way pair), 0 = none.
inline Command place_signal(i32 x, i32 y, int layer, int piece, int directions) {
    SignalItem it;
    it.x = x;
    it.y = y;
    it.layer = static_cast<u8>(layer);
    it.piece = static_cast<u8>(piece);
    it.directions = static_cast<u8>(directions);
    return set_signals({it});
}
inline Command remove_signal(i32 x, i32 y, int layer, int piece) { return place_signal(x, y, layer, piece, 0); }
// Aircraft and airports (docs/core/api.md 21). station: -1 joins one within reach, -2 a new one, or its id.
inline Command build_airport(i32 x, i32 y, i32 rot, i32 layout, i32 station = -1) { return make(CmdType::BuildAirport, x, y, rot, layout, station); }
inline Command remove_airport(u32 station) { return make(CmdType::RemoveAirport, static_cast<i32>(station)); }
inline Command buy_aircraft(u32 line, u32 station) { return make(CmdType::BuyAircraft, static_cast<i32>(line), static_cast<i32>(station)); }
inline Command sell_aircraft(u32 aircraft) { return make(CmdType::SellAircraft, static_cast<i32>(aircraft)); }
inline Command aircraft_to_hangar(u32 aircraft) { return make(CmdType::AircraftToHangar, static_cast<i32>(aircraft)); }
inline Command aircraft_set_line(u32 aircraft, u32 line) { return make(CmdType::AircraftSetLine, static_cast<i32>(aircraft), static_cast<i32>(line)); }

} // namespace cmd

// The pieces listed in a LayTrack or LiftTrack command.
void track_items_of(const Command& c, std::vector<TrackItem>& out);
void track_curves_of(const Command& c, std::vector<TrackCurve>& out); // a LayTrack's big curves
void signal_items_of(const Command& c, std::vector<SignalItem>& out);
void rail_items_of(const Command& c, std::vector<RailItem>& out);

} // namespace wb
