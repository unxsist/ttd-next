// The plan of a command: everything it would build or remove, what it costs, and every
// problem it has, with the place. World::plan() (and Sim::plan()) compute it without
// changing anything; executing the command applies exactly this plan and charges exactly
// this cost. The ghost preview draws a plan. See docs/core/api.md, "Plans".
#pragma once

#include <vector>

#include "wb/command.h"
#include "wb/types.h"

namespace wb {

enum class PlanAction : u8 {
    Build = 0,  // will be built
    Remove = 1, // will be removed
    Keep = 2,   // is there already and stays (dragging over your own track costs nothing)
};

enum class PlanWhat : u8 {
    Track = 0,    // one track piece
    Platform = 1, // a platform tile (its track piece is a separate item when it is new)
    Depot = 2,
    Signal = 3,   // signals on one piece: PlanItem::signal says for which directions
    Land = 4,     // a corner of the land moved: x, y are the corner, level its new height, d[0] the change
    Rail = 5,     // a tile's track converted: PlanItem::rail is the kind it becomes (layer as given)
    // Water (docs/core/api.md 22). Canal: level = the water's, d[4] land minus copings. Lock: piece = the
    // Edge towards its high end, level = low, rail = the rise. Quay, Shipyard: piece = the Edge facing the water.
    Canal = 20,
    Lock = 21,
    Quay = 22,
    Shipyard = 23,
    Building = 6, // a town's building cleared (an elevated station's plaza): x, y its south-west tile, cost what it takes
    Road = 7,     // a road tile: `piece` holds the arms laid (Build), taken away (Remove) or there (Keep): S 1, E 2, N 4, W 8
    RoadStop = 8, // a road station part or a road depot: `piece` its StationPartKind (0: a depot), `level` its rot
};

struct PlanItem {
    PlanAction action = PlanAction::Build;
    PlanWhat what = PlanWhat::Track;
    i32 x = 0;          // tile
    i32 y = 0;
    u8 layer = 0;       // Layer: surface, bridge, tunnel, guide (an elevated guideway)
    u8 piece = 0;       // Piece
    u8 formation = 0;   // Formation of a surface item (flat, or rising one level to a side)
    i8 level = 0;       // formation's low level, deck level or bore level, in metres
    u8 bridge_kind = 0; // index into Content::bridges, for bridge items; guideway items (layer kLayerGuide): 1 = a pylon stands here
    u8 rail = 0;        // the RailKind of track items and rail items
    u8 signal = 0;      // signal items: bit 0 = a signal for direction 0 of the piece (A to B), bit 1 = for direction 1
    bool bad = false;   // some problem names this item: draw it red
    i32 cost = 0;       // this item's price: piece, earthworks and structure together
    i8 d[4] = {0, 0, 0, 0}; // surface items: formation minus ground at the SW, SE, NE, NW corner
                            // (positive is fill, negative is cut): the banks the ghost shows
};

struct PlanProblem {
    Err code = Err::Ok;
    i32 x = -1;    // tile, when the problem is a place
    i32 y = -1;
    i32 item = -1; // index into Plan::items, or -1
    i32 n1 = 0;    // the numbers the sentence needs (see err_text and docs/core/api.md)
    i32 n2 = 0;
};

struct Plan {
    std::vector<PlanItem> items;
    std::vector<PlanProblem> problems;
    i64 cost = 0;           // total; negative means the company receives money (salvage)
    // The total split by what it pays for (the price label next to the pointer).
    i64 cost_track = 0;     // pieces, turnouts, platforms, depots
    i64 cost_earth = 0;     // fill and cut
    i64 cost_bridge = 0;
    i64 cost_tunnel = 0;
    i64 cost_vehicles = 0;
    i64 available = 0;      // what the company can spend now
    u32 id = kNoId;         // the entity the command creates, once executed
    // Extra figures, by command:
    //   BuildPlatform: info[0] houses in reach, info[1] people in reach,
    //                  info[2] passenger acceptance points, info[3] mail acceptance points
    //   BuyTrain:      info[0] seats (passenger capacity), info[1] mail capacity, info[2] length mm
    //   BuildRoadStop: as BuildPlatform, for the houses within the stop's reach (8 tiles)
    //   BuyRoadVehicle: info[0] seats, info[1] mail capacity, info[2] length mm
    i64 info[4] = {0, 0, 0, 0};
    // LayTrack: the big curves it adds (docs/core/api.md 8.1), for the ghost: draw each with
    // present::curve_line.
    std::vector<TrackCurve> curves;
    // BuildAirport (docs/core/api.md 21.1): the noise footprint (tiles x0, y0, x1, y1 inclusive)
    // and the houses inside it (map object ids), for the ghost.
    i32 noise[4] = {0, 0, -1, -1};
    std::vector<u32> noise_houses;

    bool ok() const { return problems.empty(); }
    Err first_error() const { return problems.empty() ? Err::Ok : problems[0].code; }
};

} // namespace wb
