// wb::present for the world's scenery: rivers, roads, houses, rocks, towns (docs/rules/00-core-api.md, "world
// additions"). Floats only here; nothing here feeds back into the simulation.
#include <algorithm>
#include <cmath>

#include "state.h"
#include "wb/present.h"

namespace wb::present {

using namespace wb::detail;

namespace {

float edge_yaw(Edge e) {
  switch (e) {
    case Edge::E: return 0.0f;
    case Edge::N: return 90.0f;
    case Edge::W: return 180.0f;
    default: return 270.0f;  // S
  }
}

void corners(const State& s, TileXY t, float out[4]) {
  for (int c = 0; c < 4; ++c) out[c] = float(s.ch(t, Corner(c)));
}

uint8_t road_sides(const State& s, TileXY t) { return s.in_map(t) ? uint8_t(s.td(t).road & kRoadSides) : 0; }

}  // namespace

RiverView river_view(const Sim& sim, TileXY tile) {
  RiverView v;
  v.tile = tile;
  const State& s = sim.state();
  if (!s.in_map(tile) || !s.is_river(tile)) return v;
  const TileData& d = s.td(tile);
  v.valid = true;
  corners(s, tile, v.ground);
  for (int c = 0; c < 4; ++c) v.surface[c] = v.ground[c] - kRiverSurfaceDrop;
  v.out = river_out(d.river);
  v.in_mask = river_in(d.river);
  v.links = uint8_t(v.in_mask | (1u << uint8_t(v.out)));
  v.rapid = s.eh(tile, v.out) < s.eh(tile, opposite(v.out));
  v.spring = v.in_mask == 0;
  v.mouth = (d.river & kRiverMouth) != 0;
  v.flow_yaw_deg = edge_yaw(v.out);
  return v;
}

RoadView road_view(const Sim& sim, TileXY tile) {
  RoadView v;
  v.tile = tile;
  const State& s = sim.state();
  if (!s.in_map(tile)) return v;
  const TileData& d = s.td(tile);
  const uint8_t sides = uint8_t(d.road & kRoadSides);
  if (!sides) return v;
  v.valid = true;
  v.links = sides;
  for (int e = 0; e < 4; ++e) {
    if (!(sides & (1u << e))) continue;
    const TileXY n = across(tile, Edge(e));
    if (!(road_sides(s, n) & (1u << uint8_t(opposite(Edge(e)))))) v.dead_ends = uint8_t(v.dead_ends | (1u << e));
  }
  corners(s, tile, v.ground);
  // the middle of a flat tile or a plain slope: the mean of the corners
  v.z_mid = (v.ground[0] + v.ground[1] + v.ground[2] + v.ground[3]) * 0.25f;
  if (d.pieces && d.structure == Structure::None) {
    v.crossing = true;
    v.rail = has_piece(d.pieces, Piece::WE) ? Piece::WE : Piece::SN;
    v.crossing_yaw_deg = v.rail == Piece::WE ? 0.0f : 90.0f;
  }
  v.town = d.town != 0 && !(d.road & kRoadLane);
  v.town_id = d.town;
  v.variant = uint8_t(hash64(uint64_t(s.seed) * 31 + s.ti(tile)) & 255);
  v.road_end = !(sides & (sides - 1));
  return v;
}

HouseView house_view(const Sim& sim, TileXY tile) {
  HouseView v;
  v.tile = tile;
  const State& s = sim.state();
  if (!s.in_map(tile)) return v;
  const TileData& d = s.td(tile);
  if (!d.house) return v;
  v.valid = true;
  v.kind = HouseKind(d.house - 1);
  v.facing = Edge(d.house_info & 3);
  v.zone = uint8_t((d.house_info >> 2) & 3);
  v.age = (d.house_info & kHouseAge3) ? 3 : (d.house_info & kHouseAge2) ? 2 : 1;  // 3, 4a
  v.flats = house_flats(s, d);
  v.yaw_deg = edge_yaw(v.facing);
  v.x = float(tile.x) + 0.5f;
  v.y = float(tile.y) + 0.5f;
  v.z = float(shape_of(s, tile).base);
  v.town = d.town;
  v.variant = d.variant;
  if (d.house_info & kHouseSite) {
    const TileInfo ti = sim.tile(tile);
    v.site = true;
    v.site_progress = float(ti.house.site_progress) / 100.0f;
  }
  return v;
}

RockView rock_view(const Sim& sim, TileXY tile) {
  RockView v;
  v.tile = tile;
  const State& s = sim.state();
  if (!s.in_map(tile)) return v;
  const TileData& d = s.td(tile);
  v.count = d.rocks;
  v.x = float(tile.x) + 0.5f;
  v.y = float(tile.y) + 0.5f;
  float g[4];
  corners(s, tile, g);
  v.z = (g[0] + g[1] + g[2] + g[3]) * 0.25f;
  const uint64_t h = hash64(uint64_t(s.seed) * 0x9e3779b97f4a7c15ull + s.ti(tile) * 7ull + 3);
  v.yaw_deg = float(h % 360);
  v.scale = 0.8f + 0.4f * float((h >> 16) & 255) / 255.0f;
  v.variant = uint8_t((h >> 32) & 3);
  return v;
}

TownView town_view(const Sim& sim, uint32_t id) {
  TownView v;
  const State& s = sim.state();
  const Town* tw = s.find_town(id);
  if (!tw) return v;
  v.id = tw->id;
  v.name = tw->name;
  v.size = tw->size;
  v.centre = tw->centre;
  v.lo = tw->lo;
  v.hi = tw->hi;
  v.houses = tw->houses;
  v.label_x = float(tw->centre.x) + 0.5f;
  v.label_y = float(tw->centre.y) + 0.5f;
  float g[4];
  corners(s, tw->centre, g);
  v.label_z = std::max(std::max(g[0], g[1]), std::max(g[2], g[3]));
  return v;
}

std::vector<TownView> town_views(const Sim& sim) {
  std::vector<TownView> r;
  for (const Town& tw : sim.state().towns) r.push_back(town_view(sim, tw.id));
  return r;
}

}  // namespace wb::present
