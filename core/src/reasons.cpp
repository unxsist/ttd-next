// Reason sentences and keys, and the track drag's choice of first piece.
#include "wb/commands.h"

namespace wb {

namespace {
struct ReasonRow {
  const char* key;
  const char* text;
};
constexpr ReasonRow kReasons[] = {
    {"none", ""},
    {"outside_map", "That is outside the map."},
    {"map_edge", "Nothing can be built or changed on the edge of the map."},
    {"on_water", "That cannot be built on water."},
    {"water_edge", "Track cannot end at the water's edge."},
    {"wrong_slope", "The land slopes the wrong way here."},
    {"too_high", "The land cannot go any higher."},
    {"too_low", "The land cannot go any lower."},
    {"track_would_move", "There is track here: its ends would move."},
    {"bridge_in_way", "A bridge is in the way."},
    {"tunnel_in_way", "A tunnel is in the way."},
    {"track_in_way", "Remove the track here first."},
    {"train_in_way", "A train is on this track."},
    {"under_bridge", "The land would touch the bridge above."},
    {"dig_into_tunnel", "The land would cut into a tunnel."},
    {"nothing_to_build", "That track is already there."},
    {"nothing_to_remove", "There is no track to remove here."},
    {"bridge_not_straight", "A bridge must run straight along a row or column."},
    {"bridge_too_short", "A bridge must span at least one tile."},
    {"bridge_too_long", "That bridge is too long: at most 64 tiles."},
    {"bridge_head_slope", "A bridge end needs flat land or a slope down towards the bridge."},
    {"bridge_ends_differ", "Both ends of a bridge must be at the same height."},
    {"bridge_land_too_high", "The land under the bridge is too high."},
    {"bridge_crossing", "Another bridge is in the way at that height."},
    {"no_bridge", "There is no bridge end here."},
    {"tunnel_not_incline", "A tunnel must start on a plain slope."},
    {"tunnel_at_water", "A tunnel cannot start at the water's edge."},
    {"tunnel_uneven_exit", "The tunnel would come out on uneven land."},
    {"tunnel_too_long", "A tunnel can be at most 40 tiles long."},
    {"tunnel_leaves_map", "The tunnel would leave the map."},
    {"tunnel_crossing", "Another tunnel is in the way at that height."},
    {"no_tunnel", "There is no tunnel mouth here."},
    {"no_track", "There is no track here."},
    {"track_too_short", "There is not enough track here for a train."},
    {"too_many_trains", "There can be at most 250 trains."},
    {"no_train", "There is no such train."},
    {"nothing_to_undo", "There is nothing to undo."},
    {"nothing_to_redo", "There is nothing to redo."},
    {"bad_command", "That command is not valid."},
    {"station_in_way", "A station is in the way."},
    {"depot_in_way", "A depot is in the way."},
    {"join_two_stations", "This would join two stations."},
    {"station_too_large", "A station can be at most 16 by 16 tiles."},
    {"no_station", "There is no station here."},
    {"no_depot", "There is no depot here."},
    {"nothing_to_remove_here", "There is nothing to remove here."},
    {"train_in_station", "A train is at this platform."},
    {"vehicles_in_depot", "There are vehicles inside this depot."},
    {"station_in_orders", "Trains have orders for this: remove it with the remove tool instead."},
    {"bad_name", "A name needs 1 to 32 letters."},
    {"name_taken", "Another station already has that name."},
    {"not_in_depot", "The train must be stopped inside a depot."},
    {"train_full", "A train can have at most 15 wagons."},
    {"no_engine", "This row of wagons has no engine."},
    {"in_depot", "The train is in a depot."},
    {"no_depot_reachable", "No depot can be reached from here."},
    {"no_such_order", "There is no such order."},
    {"too_many_orders", "A train can have at most 64 orders."},
    {"not_a_station_order", "Only an order for a station can be non-stop."},
    {"river_here", "A river runs here."},
    {"house_here", "A house stands here."},
    {"road_in_way", "A road is in the way."},
    {"towns_not_clearable", "Towns cannot be cleared yet."},
    {"crossing_shape", "Track can cross a road only straight across a straight road, on flat land."},
    // land adjusts
    {"land_held_water", "The water's edge keeps the land from moving."},
    {"land_held_river", "The river here keeps the land from moving."},
    {"land_held_house", "A house here keeps the land from moving."},
    {"land_held_road", "The road here keeps the land from moving."},
    {"too_steep_to_shape", "The hill is too steep here: use a straight ramp, a tunnel, or shape the land first."},
    // 1c: signals
    {"signal_not_here", "A signal can only stand on plain track, not on a junction or crossing."},
    {"signal_on_structure", "A signal cannot stand on a station, depot, bridge end, tunnel mouth or level crossing."},
    {"no_signal", "There is no signal here."},
    {"signals_in_way", "Remove the signals here first."},
    {"path_signal_one_way", "A path signal faces one way only."},
    {"signal_already_there", "That signal is already there."},
    {"layout_unusual", "This layout is unusual: signal it by hand."},
    {"nothing_to_signal", "There is no junction, station or line here to signal."},
    {"suggestion_in_place", "These signals are already in place."},
    {"train_wrecked", "This train is wrecked: it will be cleared away."},
    // 2a
    {"locked", "This is not researched yet."},
    {"not_enough_goods", "There are not enough goods in the stock."},
    {"works_in_way", "A works is in the way."},
    {"no_works", "There is no works here."},
    {"source_not_removable", "A woodcutters' camp cannot be removed."},
    {"not_placeable", "That cannot be placed by hand."},
    {"no_such_node", "There is no such research."},
    {"node_later", "That research comes later."},
    {"node_open", "That research is done already."},
    // 3
    {"tender_with_engine", "A tender goes with its engine."},
    {"train_full_long", "A train can have at most 22 wagons."},
    // 3b
    {"works_of_map", "This works belongs to the map."},
    // 4a
    {"rear_with_engine", "The rear half goes with its engine."},
    // 3d (s3d-core-c)
    {"depot_beyond_train", "The depot ahead lies beyond a train that faces this one, and no depot lies behind."},
};
static_assert(sizeof(kReasons) / sizeof(kReasons[0]) == size_t(Reason::Count), "one row per reason");
}  // namespace

const char* reason_text(Reason r) { return uint8_t(r) < uint8_t(Reason::Count) ? kReasons[uint8_t(r)].text : ""; }
const char* reason_key(Reason r) { return uint8_t(r) < uint8_t(Reason::Count) ? kReasons[uint8_t(r)].key : ""; }

Piece track_drag_piece(TileXY start, int fx, int fy, TileXY end) {
  const int u = fx - 128, v = fy - 128;  // from the tile's middle, 1/256 tile
  const int dx = end.x - start.x, dy = end.y - start.y;
  const int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  if (dx == 0 && dy == 0) {
    const int au = u < 0 ? -u : u, av = v < 0 ? -v : v;
    if (au > 48 && av > 48) {  // near a corner: the corner piece cutting it off
      if (u < 0) return v < 0 ? Piece::SW : Piece::NW;
      return v < 0 ? Piece::SE : Piece::NE;
    }
    return au >= av ? Piece::WE : Piece::SN;
  }
  // Eight directions: an axis when one offset is more than twice the other, else a diagonal.
  if (adx > 2 * ady) return Piece::WE;
  if (ady > 2 * adx) return Piece::SN;
  if ((dx > 0) == (dy > 0)) {
    // the NE-SW diagonal: pieces SE and NW alternate; the press side picks which comes first
    return u - v > 0 ? Piece::SE : Piece::NW;
  }
  // the NW-SE diagonal: pieces SW and NE
  return u + v < 0 ? Piece::SW : Piece::NE;
}

}  // namespace wb
