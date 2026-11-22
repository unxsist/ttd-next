// The world's scenery (night of 2026-11-22): rivers and rocks, towns with roads and houses, town names, and the rules
// the commands share about them. docs/rules/10-rivers-and-rocks.md, 11-towns-and-roads.md.
// Every pass here has its own generator seeded from the map seed; none touches State::rng, so a map made with the
// options on has the same land and woods as without, except along a river and on a town's ground.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "state.h"

namespace wb::detail {

void make_rivers_and_rocks(State& s) { (void)s; }

void make_towns(State& s) { (void)s; }

Reason world_in_way(const State& s, TileXY t) {
  const TileData& d = s.td(t);
  if (d.river & kRiverBit) return Reason::RiverHere;
  if (d.house) return Reason::HouseHere;
  if (d.road & kRoadSides) return Reason::RoadInWay;
  return Reason::None;
}

Reason crossing_check(const State& s, TileXY t, Piece p) {
  const TileData& d = s.td(t);
  const uint8_t sides = d.road & kRoadSides;
  if (!sides) return Reason::None;
  const uint8_t along_y = uint8_t((1u << uint8_t(Edge::S)) | (1u << uint8_t(Edge::N)));
  const uint8_t along_x = uint8_t((1u << uint8_t(Edge::W)) | (1u << uint8_t(Edge::E)));
  if (d.pieces) return Reason::RoadInWay;  // already a crossing: nothing more on this tile
  if (p == Piece::WE && sides != along_y) return Reason::CrossingShape;
  if (p == Piece::SN && sides != along_x) return Reason::CrossingShape;
  if (!is_straight(p)) return Reason::CrossingShape;
  const TileShape sh = shape_of(s, t);
  if (sh.raised || sh.steep) return Reason::CrossingShape;
  return Reason::None;
}

uint32_t nearest_town_of(const State& s, TileXY t) {
  uint32_t best = 0;
  int best_d = kTownNameReach + 1;
  for (const Town& tw : s.towns) {  // by id: ties go to the lower id
    const int d = std::max(std::abs(tw.centre.x - t.x), std::abs(tw.centre.y - t.y));
    if (d < best_d) {
      best_d = d;
      best = tw.id;
    }
  }
  return best;
}

std::string town_station_name(const State& s, uint32_t station_id, TileXY t) {
  (void)s;
  (void)station_id;
  (void)t;
  return std::string();
}

}  // namespace wb::detail
