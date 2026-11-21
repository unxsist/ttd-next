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
    {"too_many_trains", "There can be at most 16 trains."},
    {"no_train", "There is no such train."},
    {"nothing_to_undo", "There is nothing to undo."},
    {"nothing_to_redo", "There is nothing to redo."},
    {"bad_command", "That command is not valid."},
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
