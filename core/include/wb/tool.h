// Building tools: they turn what the player points at into a command. They only read the
// map (so the front end can run them on a snapshot, on any thread), choose nothing at random,
// and change nothing. What comes out is an ordinary command: hand it to Sim::plan() for the
// ghost and the price, and to Sim::submit() to build. See docs/core/api.md, "Building".
#pragma once

#include <string>
#include <vector>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/map.h"
#include "wb/track.h"

namespace wb::tool {

// A track node: the midpoint of a tile edge, in half-tile units (4 m). Exactly one of hx, hy
// is odd. Node (hx, hy) is at (4 hx, 4 hy) metres.
struct Node {
    i32 hx = 0;
    i32 hy = 0;
};

// The node nearest to a point on the map (millimetres).
Node nearest_node(i32 x_mm, i32 y_mm);

enum class Profile : u8 {
    FollowGround = 0, // the cheapest sensible profile: banks and cuttings, bridges and tunnels where needed
    StayLevel = 1,    // keep the starting level, bridging and tunnelling freely
};

// A stretch of a drag the player wants carried one way (docs/mechanics/19 4.1): every route tile
// inside the rectangle (tiles, inclusive) is a bridge, a tunnel, or on the ground (banks and
// cuttings, no structure). Where that is not possible the plan says why, tile by tile.
enum class Force : u8 { Ground = 1, Bridge = 2, Tunnel = 3 };
struct ForceStretch {
    i32 x0 = 0, y0 = 0, x1 = -1, y1 = -1;
    Force kind = Force::Ground;
};

struct DragOptions {
    u8 company = 0;
    bool bend_late = false;  // the dogleg has two shapes: along the axis first, then at 45 degrees
                             // (default), or at 45 degrees first
    Profile profile = Profile::FollowGround;
    i32 start_level = -1;    // level at the start when it is not on existing track; -1 = the ground there
    i32 end_level = -1;      // level at the end; -1 = whatever is cheapest (existing track there always wins)
    i32 bridge_kind = -1;    // index into Content::bridges; -1 = the cheapest kind that fits each bridge
    u8 rail = 0;             // kRailPlain for ordinary track, kRailMaglev for a guideway (wires and high speed: rail_along)
    bool elevated = false;   // with rail kRailMaglev: an elevated guideway on pylons (docs/core/api.md 17.8): about
                             // 9 m up over whatever lies below, pylons where they can stand, ramps down to
                             // track it meets at its ends. Its items (layer kLayerGuide) are the ghost: levels,
                             // and bridge_kind 1 where a pylon stands.
    i32 curve_radius_m = -1; // big curves at the route's bends (docs/core/api.md 8.1): -1 none (45 degree kinks;
                             // an elevated guideway always takes curves), 0 the widest that fits, else
                             // this radius. The command carries them (Plan::curves for the ghost).
    i32 grade_tiles = 1;     // the steepest gradient: at least this many tiles of route per metre of climb, 1..8
                             // (1 = 1 in 8, 12.5 %, the steepest track allows; 2 = 1 in 16; 4 = 1 in 32)
    std::vector<ForceStretch> force; // stretches the player wants bridged, tunnelled or kept on the ground
    bool match_parallel = true; // keep level with parallel track on the next tile over (a double track
                                // reads as one line), where that costs little more
    // Double track (docs/core/api.md 25.6): 2 lays a second line beside the first, a track over on the
    // left of the drag's direction (twin_right: on the right), at the first line's level tile by tile,
    // sharing its structures. Big curves are not laid on a double drag (kinks).
    i32 tracks = 1;
    bool twin_right = false;
    // Signals laid with the track: one every `signal_every` tiles (0: none), on plain pieces, never on a
    // turnout, a crossing or the tile at a bridge's end. Single track: a pair that keeps it two-way
    // (signals_one_way: one-way in the drag's direction). Double track: each line one-way, left-hand
    // running (trains keep to the line on their left; with twin_right, to their right).
    i32 signal_every = 0;
    bool signals_one_way = false;
    bool buy_buildings = false;
    // A drag that ends on a platform's end also lays the station's throat: a ladder to every platform track
    // beside it (docs/core/api.md 25.9). Off by default (scripted layouts lay their own); the game's tool sets it.
    // Night 5, deterministic building (docs/mechanics/02 "Night 5: deterministic building"). All off by default: the
    // map generator, the autopilot and the scripted layouts build as before; the game's track tool turns them on.
    // curve_size: the big curves come in three fixed sizes (curve_size_m): -1 as curve_radius_m says; 0 the widest of the
    // three that fits at each bend (a bend with no room for the tight one keeps its 45 degree kink; a guideway's free end
    // runs on until the tight one fits); 1 tight, 2 normal, 3 wide: that size, the free end running on until it fits.
    i32 curve_size = -1;
    // player: the command carries the player's rules for its plan (Err::KinkTooClose: two kinks closer than a tile, or
    // a 90 degree corner in two), and a join never runs the drag along the track it joins.
    bool player = false;
    // bridge_roads: a road is crossed by a bridge, or a tunnel through a hill, never on the level unless level_crossing.
    bool bridge_roads = false;
    bool level_crossing = false;
    bool station_throat = false; // buy and clear the town's houses, shops and the like that stand in the way
                                // (not industries, works or buildings a town keeps): priced in the plan
                                // (a Cleared part), put back by undo
};

// Track from one node to another: a run in one of the eight headings, at most one 45 degree
// bend, then a run in the neighbouring heading. Every tile gets a level: earthworks within
// 3 m of fill and 6 m of cut, a bridge where the ground is further below, a tunnel where it
// is further above. If `to` cannot be reached exactly by such a route, the route ends at the
// nearest node that can. The result is a LayTrack command listing every piece (empty when
// there is no route, or the ends differ more in height than track can climb between them).
// `reached`, when given, receives the node the route really ends at.
Command drag_track(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached = nullptr);

// Track from one node to another along a route that finds its way (docs/mechanics/19 4.7): round
// buildings, industries, stations and depots and other companies' track; across roads square on the
// level or on a bridge; across water and over other track on straights; 45 degree turns only, as few
// bends as it can, near the line from `from` to `to` (within 40 % of its length either side, at least
// 8 tiles). The profile, structures, parts and price as drag_track. When `to` cannot be reached, the
// route ends at the reachable node nearest to it (`reached` says where). An empty command when no
// piece can be laid from `from` at all.
Command route_track(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* reached = nullptr);

// The big curves (docs/core/api.md 8.1) that fit a route's 45 degree bends: at each bend, the radius
// asked for (radius_m > 0) or the widest that fits between its neighbours (0), at least `least_mm`
// (0: the map's own rule at each corner, curve_least_radius_mm: a guideway 200 m near its stations);
// a bend with no room for one keeps its kink. The route's pieces between each curve's ends
// become its staircase. Returns the curves, in order along the route.
// `skip` lists corner nodes whose bends keep their kink (lay_route: a curve the profile would put
// partly on a bridge or in a tunnel).
// `sizes_m` (night 5), when given with radius_m 0: three radii in metres, tight to wide: the widest of them that fits.
// `start_less`, `end_less` (night 5): pieces of straight kept clear of a curve at the route's start and end (a join where
// the track there turns: the curve must not end on the kink).
std::vector<TrackCurve> fit_curves(const Map& map, std::vector<PieceRef>& route, Layer layer, i32 radius_m, i32 least_mm, const std::vector<Node>* skip = nullptr,
                                   const i32* sizes_m = nullptr, i32 start_less = 0, i32 end_less = 0);

// Track along any route: consecutive directed surface pieces (PieceRef, direction of travel),
// each starting where the last ended and at most 45 degrees round from it. The profile is
// chosen as for drag_track (banks, cuttings, bridges and tunnels by arithmetic; the levels of
// track already at either end). For tools that find their own way: the autopilot, a path tool.
// An empty command when the route does not join up.
// `curves`, when given, are the route's big curves as they are (its pieces already their
// staircases), instead of fitting them (fit_curves).
Command lay_route(const Map& map, const Content& content, const std::vector<PieceRef>& route, const DragOptions& options,
                  const std::vector<TrackCurve>* curves = nullptr);

// The same route, as a LiftTrack command for the pieces that exist along it.
Command drag_remove(const Map& map, Node from, Node to, const DragOptions& options);

// Platforms: `length` tiles of platform along `axis` starting at tile (x, y) and running
// east or north. Where there is no track yet it is laid; the level is that of track already
// under or next to the run, else the ground. `station` joins an existing station (kNoId: a
// new one, or the station the run touches).
Command platform(const Map& map, i32 x, i32 y, Axis axis, i32 length, u32 station = kNoId, u8 company = 0);

// A platform that sizes itself (docs/core/api.md 25.8): long enough for the company's longest train
// (`longest_train_mm`, from the snapshot's TrainView::length_mm; 0: none yet, five tiles), plus a little
// room, along the track under tile (x, y) (else along `axis`), centred on it as far as it can be while
// both ends stay clear of turnouts, crossings and other stations. As platform() otherwise.
Command platform_for(const Map& map, i32 x, i32 y, Axis axis, i32 longest_train_mm, u32 station = kNoId, u8 company = 0);

// A depot on tile (x, y) whose track leaves through `entry`. The level is that of track
// already at that node, else the ground.
Command depot(const Map& map, i32 x, i32 y, Edge entry, u8 company = 0);

// The corner of the land nearest to a point (millimetres): what cmd::shape_land raises or lowers.
inline void nearest_corner(i32 x_mm, i32 y_mm, i32& corner_x, i32& corner_y) {
    corner_x = (x_mm + kHalfTileMm) / kTileMm;
    corner_y = (y_mm + kHalfTileMm) / kTileMm;
}

// Upgrade (or take back) the track along a drag in place: every tile of the route that has track
// becomes `kind` (kRailElectric wires it, kRailHighSpeed relays it, kRailPlain takes it back). A
// SetRail command; its plan prices each tile.
Command rail_along(const Map& map, Node from, Node to, u8 kind, u8 company = 0);

// Signals along existing track, from one node to another by the same dogleg as drag_track:
// one every `spacing` tiles (the longest train that will run there, plus two, is a good
// number), each facing a train that runs the way of the drag, so the track becomes one-way
// that way. With `both`, two-way pairs: the track stays open both ways. Junction tiles are
// skipped. A SetSignals command.
Command signals_along(const Map& map, Node from, Node to, i32 spacing, bool both, u8 company = 0);

// How long a train can be to stand at a signal on directed piece `at` (PieceRef) clear of the
// junction behind it: the track back to the nearest turnout, crossing or signal facing the
// same way, in millimetres (at most 2 km). A train waits at the signal only if it is shorter
// than this by 3.5 m (balance::kSignalMarginMm + kFitMarginMm); a longer one is taken on to
// the next signal.
i32 standing_room_mm(const Map& map, PieceRef at);

// The shortest way along existing track from piece `a` (either way) to piece `b` (any direction):
// directed pieces in travel order, `a`'s first. Empty when no track joins them within `most` pieces.
std::vector<PieceRef> track_path(const Map& map, PieceRef a, PieceRef b, u32 most = 4000);

// A passing loop (docs/core/api.md 25.11): a second track beside the existing track from piece `a` to
// piece `b` (track_path), on its left (seen from `a` towards `b`) or right, joined to it by points at
// both ends, signalled for left-hand running (each track one-way, an exit signal before the far points),
// all one LayTrack command (one undo). Empty command and `why` when it cannot be made.
Command passing_loop(const Map& map, const Content& content, PieceRef a, PieceRef b, bool left, const DragOptions& options, std::string* why = nullptr);

// A drag that starts or ends on or beside existing track joins it (docs/core/api.md 25.11): an end not on
// track with a node of existing track within a tile of it moves to that node, the nearest one the drag
// reaches and meets at 45 degrees or less (points there); both ends alike. Otherwise drag_track as
// asked. `end`: the node it ends at; `joined`: whether it joins existing track at either end.
Command drag_join(const Map& map, const Content& content, Node from, Node to, const DragOptions& options, Node* end = nullptr, bool* joined = nullptr);

// Night 5: the three curve sizes (radius in metres) for ordinary track and for a guideway: 1 tight, 2 normal, 3 wide.
i32 curve_size_m(bool guideway, i32 size);

// Night 5: a second track beside existing track (docs/mechanics/02 "Night 5"): from piece `a` to piece `b` along the
// track (track_path), one track-spacing over on its left (seen from a towards b) or right: the same straights a tile over,
// the parallel diagonals on the same tiles, at the line's own levels, with no points (join it with the track tool or a
// passing loop). Not beside a big curve (its tiles are its own). One LayTrack command; empty and `why` when it cannot be made.
Command parallel_track(const Map& map, const Content& content, PieceRef a, PieceRef b, bool left, const DragOptions& options, std::string* why = nullptr);

// Night 5: the stations whose platforms lie on track joined to the track on tile (x, y), within `most` pieces either way
// (sorted ids, each once). The station tool sizes a platform on a line for the longest train calling at them.
std::vector<u32> stations_along(const Map& map, i32 x, i32 y, u32 most = 3000);

// A depot that faces the track (docs/core/api.md 25.13): on tile (x, y), its door on the edge whose stub
// to existing track within three tiles is shortest (the stub leaves the door straight on or at 45 degrees
// and meets the track at 45 degrees or less, points there), the pointer's edge first among equals; with
// no track in reach, the door on the pointer's edge and no stub. `stub` is a LayTrack (empty when the
// door already meets track, or none is in reach): execute `depot`, then `stub`.
struct DepotPick {
    Command depot;
    Command stub;
    Edge entry = kEdgeS;
    bool joined = false; // its door meets existing track (now, or by the stub)
    i32 level = -1;      // the level it stands at with a stub: the track it joins (-1: the ground's)
};
DepotPick depot_facing(const Map& map, const Content& content, i32 x, i32 y, Edge pointer_edge, const DragOptions& options);

// ---- A signal where the player points (docs/core/api.md 25.10) ------------------------------
// The piece of track nearest a point on the map (x_mm, y_mm: 8000 to a tile), measured to the line the
// screen draws (a big curve's arc, not its staircase of tiles), on the surface, a bridge deck or a
// guideway, within kSignalPickMm; a signal at the end of that piece nearer the point, facing trains that
// run towards that end (`both`: a two-way pair). Never on points or a crossing: then the nearest plain
// piece within twice the reach. `ok` false: `reason` says why in a sentence (no track there, only
// points, someone else's track).
constexpr i32 kSignalPickMm = 6000;
struct SignalPick {
    bool ok = false;
    SignalItem item;          // the piece, and in `directions` what it has after the click adds the signal
    PieceRef ref = 0;         // the directed piece: a train running this way meets the signal at its end
    u8 has = 0;               // the directions the piece has signals for now (SignalItem::directions)
    i32 at_x_mm = 0;          // where the signal stands: the piece's end, on the drawn line
    i32 at_y_mm = 0;
    i32 off_mm = 0;           // from the point to the drawn line
    i32 room_mm = 0;          // standing_room_mm(ref): how long a train can wait at it
    Err why = Err::Ok;
    std::string reason;
};
SignalPick signal_at(const Map& map, i32 x_mm, i32 y_mm, bool both, u8 company = 0);

// Signals along the track itself between two picks (signal_at), from `from` towards `to` the way the
// track runs (through big curves and over points, the shortest way): one every `spacing` pieces from
// the first, facing trains that run from `from` to `to` (one-way) or pairs (`both`); never on points.
// A SetSignals command; empty when no track joins them within 4000 pieces.
Command signals_between(const Map& map, const SignalPick& from, const SignalPick& to, i32 spacing, bool both, u8 company = 0);

} // namespace wb::tool
