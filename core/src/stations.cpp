// Stations and depots: building, joining, removing, names (docs/rules/07-stations.md, 08-depots-and-vehicles.md).
// Planned against the state like every command: the plan is the Outcome plus an UndoEntry.
#include <algorithm>
#include <string>

#include "state.h"

namespace wb::detail {

namespace {
constexpr int64_t kPriceStation = 300;
constexpr int64_t kPriceStationRemove = -75;
constexpr int64_t kPriceDepot = 800;
constexpr int64_t kPriceDepotRemove = -200;
constexpr int64_t kPricePiece = 100;       // as track (commands.cpp)
constexpr int64_t kPriceFoundation = 250;  // as track
constexpr int64_t kPriceTree = 20;         // as track

Outcome refused(Reason r) {
  Outcome o;
  o.reason = r;
  return o;
}

void add_tile_change(Outcome& o, TileXY t) {
  for (const TileXY& u : o.tiles_changed)
    if (u == t) return;
  o.tiles_changed.push_back(t);
}

bool under_bridge(const State& s, TileXY t) {
  const uint32_t i = s.ti(t);
  return (i < s.over_x.size() && s.over_x[i]) || (i < s.over_y.size() && s.over_y[i]);
}

// Can a level straight piece along `axis` lie on this tile (flat, or on a foundation)? Reason::None if so.
Reason level_piece_ground(const State& s, TileXY t, Axis axis) {
  if (s.is_water(t)) return Reason::OnWater;
  const Piece p = axis_piece(axis);
  const int ha = s.eh(t, piece_from(p)), hb = s.eh(t, piece_to(p));
  if (ha != hb) return Reason::WrongSlope;
  if (ha == 0) return Reason::WaterEdge;
  return Reason::None;
}

// Our own name maker: an invented first part and an ending.
const char* const kNameStart[] = {"Ash",  "Bram", "Cal",  "Dun",  "Elm",  "Fen",  "Gor",  "Hal",  "Ivy",  "Kel",
                                  "Lark", "Mar",  "Nor",  "Oak",  "Pen",  "Quen", "Ros",  "Sel",  "Tam",  "Ulm",
                                  "Vey",  "Wil",  "Yar",  "Bel",  "Cor",  "Dray", "Fal",  "Hob",  "Lin",  "Mel"};
const char* const kNameEnd[] = {"bridge", "ford",  "wick",  "stead", "hollow", "mere", "by",    "combe",
                                "dale",   "field", "holt",  "ley",   "minster", "ness", "stow",  "worth",
                                "brook",  "hithe", "marsh", "moor",  "ton",    "well", "wold",  "haven"};
constexpr uint32_t kStarts = sizeof(kNameStart) / sizeof(kNameStart[0]);
constexpr uint32_t kEnds = sizeof(kNameEnd) / sizeof(kNameEnd[0]);

bool name_used(const State& s, const std::string& n, uint32_t except) {
  for (const Station& st : s.stations)
    if (st.id != except && st.name == n) return true;
  return false;
}

std::string make_station_name(const State& s, uint32_t id) {
  for (uint64_t k = 0; k < 4096; ++k) {
    const uint64_t h = hash64(s.seed * 0x9e3779b97f4a7c15ull + uint64_t(id) * 0x632be59bd9b4e019ull + k);
    std::string n = std::string(kNameStart[h % kStarts]) + kNameEnd[(h >> 20) % kEnds];
    if (!name_used(s, n, 0)) return n;
  }
  return "Station " + std::to_string(id);
}

// Delete every order for (kind, target) from every train (and a "send to depot" to it); record the new lists.
void strip_orders(const State& s, OrderKind kind, uint32_t target, UndoEntry* e) {
  if (!e) return;
  for (const Train& tr : s.trains) {
    bool any = kind == OrderKind::Depot && tr.send_depot == target;
    for (const Order& o : tr.orders) any = any || (o.kind == kind && o.target == target);
    if (!any) continue;
    UndoEntry::OrderList ol;
    ol.send_depot = (kind == OrderKind::Depot && tr.send_depot == target) ? 0 : tr.send_depot;
    ol.lost = 0;
    int32_t cur = tr.cur;
    for (int32_t i = 0; i < int32_t(tr.orders.size()); ++i) {
      const Order& o = tr.orders[size_t(i)];
      if (o.kind == kind && o.target == target) {
        if (i < tr.cur) --cur;
        continue;
      }
      ol.orders.push_back(o);
    }
    ol.cur = ol.orders.empty() ? 0 : std::clamp(cur, 0, int32_t(ol.orders.size()) - 1);
    if (!ol.orders.empty() && cur >= int32_t(ol.orders.size())) ol.cur = 0;
    e->orders.push_back({tr.id, std::move(ol)});
  }
}

void rect_of(TileXY a, TileXY b, TileXY& lo, TileXY& hi) {
  lo = {std::min(a.x, b.x), std::min(a.y, b.y)};
  hi = {std::max(a.x, b.x), std::max(a.y, b.y)};
}
}  // namespace

Outcome plan_build_station(const State& s, const BuildStation& c, UndoEntry* e) {
  if (uint8_t(c.axis) > 1) return refused(Reason::BadCommand);
  if (!s.in_map(c.a) || !s.in_map(c.b)) return refused(Reason::OutsideMap);
  TileXY lo, hi;
  rect_of(c.a, c.b, lo, hi);
  if (hi.x - lo.x + 1 > kMaxStationSpread || hi.y - lo.y + 1 > kMaxStationSpread)
    return refused(Reason::StationTooLarge);
  const Piece piece = axis_piece(c.axis);
  Outcome o;
  // which stations does it touch (by an edge) or overlap?
  std::vector<uint32_t> touched;
  std::vector<TileXY> touch_tiles;
  for (int y = lo.y - 1; y <= hi.y + 1; ++y)
    for (int x = lo.x - 1; x <= hi.x + 1; ++x) {
      const bool corner = (x < lo.x || x > hi.x) && (y < lo.y || y > hi.y);
      if (corner || !s.in_map({x, y})) continue;
      const TileData& d = s.td({x, y});
      if (d.structure != Structure::Station) continue;
      if (std::find(touched.begin(), touched.end(), d.structure_id) == touched.end()) touched.push_back(d.structure_id);
      touch_tiles.push_back({x, y});
    }
  std::sort(touched.begin(), touched.end());
  if (touched.size() > 1) {
    o.reason = Reason::JoinTwoStations;
    for (const TileXY& t : touch_tiles)
      if (s.td(t).structure_id != touched.front()) o.tiles_refused.push_back(t);
    return o;
  }
  const uint32_t join = touched.empty() ? 0 : touched.front();
  // the spread of the joined station
  if (join) {
    auto it = s.station_tiles.find(join);
    TileXY blo = lo, bhi = hi;
    if (it != s.station_tiles.end())
      for (uint32_t i : it->second) {
        const TileXY t = s.txy(i);
        blo = {std::min(blo.x, t.x), std::min(blo.y, t.y)};
        bhi = {std::max(bhi.x, t.x), std::max(bhi.y, t.y)};
      }
    if (bhi.x - blo.x + 1 > kMaxStationSpread || bhi.y - blo.y + 1 > kMaxStationSpread)
      return refused(Reason::StationTooLarge);
  }
  const uint32_t id = join ? join : s.next_station;
  bool any_existing = false;
  for (int y = lo.y; y <= hi.y; ++y)
    for (int x = lo.x; x <= hi.x; ++x) {
      const TileXY t{x, y};
      Reason r = Reason::None;
      const TileData& d = s.td(t);
      if (!s.in_inner(t)) r = Reason::MapEdge;
      else if (d.structure == Structure::Station) {
        if (d.structure_id == join && d.pieces == piece_bit(piece)) {
          any_existing = true;
          continue;
        }
        r = Reason::StationInWay;
      } else if (d.structure == Structure::BridgeHead) r = Reason::BridgeInWay;
      else if (d.structure == Structure::TunnelMouth) r = Reason::TunnelInWay;
      else if (d.structure == Structure::Depot) r = Reason::DepotInWay;
      else if (world_in_way(s, t) != Reason::None) r = world_in_way(s, t);  // a river, a house, a road
      else if (d.pieces && d.pieces != piece_bit(piece)) r = Reason::TrackInWay;
      else if (d.pieces && any_train_on_tile(s, t)) r = Reason::TrainInWay;
      else if (under_bridge(s, t)) r = Reason::BridgeInWay;
      else r = level_piece_ground(s, t, c.axis);
      if (r != Reason::None) {
        if (o.reason == Reason::None) o.reason = r;
        o.tiles_refused.push_back(t);
        continue;
      }
      if (!o.tiles_refused.empty()) continue;  // refused anyway: only collect the problem tiles
      TileData nd = d;
      nd.pieces = piece_bit(piece);
      nd.structure = Structure::Station;
      nd.structure_id = id;
      nd.trees = 0;
      nd.tree_kind = 0;
      nd.rocks = 0;
      if (d.rocks) {
        o.rocks_cleared.push_back(t);
        o.price.rocks += kPriceRocks;
      }
      clear_field(s, t, nd, o);  // fields (docs/rules/12-fields.md)
      o.platforms_added.push_back({t, piece});
      o.price.station += kPriceStation;
      if (!d.pieces) o.pieces_added.push_back({t, piece});
      if (!(d.pieces && tile_needs_foundation(s, t, d.pieces)) && tile_needs_foundation(s, t, nd.pieces)) {
        o.price.foundation += kPriceFoundation;
        o.foundations_added.push_back(t);
      }
      if (d.trees) {
        o.trees_cleared.push_back(t);
        o.price.trees += kPriceTree * d.trees;
      }
      add_tile_change(o, t);
      if (e) e->tiles.push_back({s.ti(t), nd});
    }
  if (!o.tiles_refused.empty()) {
    Outcome r;
    r.reason = o.reason;
    r.tiles_refused = std::move(o.tiles_refused);
    return r;
  }
  if (o.platforms_added.empty()) return refused(any_existing ? Reason::NothingToBuild : Reason::BadCommand);
  o.ok = true;
  o.station = id;
  if (!join) {
    Station st;
    st.id = id;
    st.name = works_station_name(s, lo, hi);  // s3d-core-c: on a demand map a works' station after the works
    if (st.name.empty()) st.name = town_station_name(s, id, {(lo.x + hi.x) / 2, (lo.y + hi.y) / 2});  // world: the town
    if (st.name.empty()) st.name = make_station_name(s, id);
    o.stations_added.push_back(st);
    if (e) {
      e->stations.push_back({id, st});
      e->next_station = s.next_station + 1;
    }
  }
  return o;
}

Outcome plan_remove_station(const State& s, const RemoveStation& c, UndoEntry* e) {
  if (!s.in_map(c.a) || !s.in_map(c.b)) return refused(Reason::OutsideMap);
  TileXY lo, hi;
  rect_of(c.a, c.b, lo, hi);
  Outcome o;
  std::map<uint32_t, size_t> removed;  // station -> tiles removed
  for (int y = lo.y; y <= hi.y; ++y)
    for (int x = lo.x; x <= hi.x; ++x) {
      const TileXY t{x, y};
      const TileData& d = s.td(t);
      if (d.structure != Structure::Station) continue;
      if (any_train_on_tile(s, t)) {
        Outcome r;
        r.reason = Reason::TrainInStation;
        r.tiles_refused.push_back(t);
        return r;
      }
      for (int p = 0; p < kPieceCount; ++p)
        if (has_piece(d.pieces, Piece(p))) {
          o.platforms_removed.push_back({t, Piece(p)});
          o.pieces_removed.push_back({t, Piece(p)});
        }
      ++removed[d.structure_id];
      o.price.removal += kPriceStationRemove;
      add_tile_change(o, t);
      if (e) {
        TileData nd = d;
        nd.pieces = 0;
        nd.structure = Structure::None;
        nd.structure_id = 0;
        e->tiles.push_back({s.ti(t), nd});
      }
    }
  if (removed.empty()) return refused(Reason::NothingToRemoveHere);
  o.ok = true;
  for (const auto& [id, n] : removed) {
    auto it = s.station_tiles.find(id);
    if (it == s.station_tiles.end() || it->second.size() != n) continue;
    const Station* st = s.find_station(id);
    if (!st) continue;
    o.stations_removed.push_back(*st);
    if (e) {
      e->stations.push_back({id, std::nullopt});
      strip_orders(s, OrderKind::Station, id, e);
    }
  }
  return o;
}

Outcome plan_build_depot(const State& s, const BuildDepot& c, UndoEntry* e) {
  if (uint8_t(c.exit) > 3) return refused(Reason::BadCommand);
  const TileXY t = c.tile;
  auto at = [](Reason r, TileXY u) {
    Outcome o;
    o.reason = r;
    o.tiles_refused.push_back(u);
    return o;
  };
  if (!s.in_map(t)) return refused(Reason::OutsideMap);
  if (!s.in_inner(t)) return at(Reason::MapEdge, t);
  const TileData& d = s.td(t);
  if (d.structure == Structure::BridgeHead) return at(Reason::BridgeInWay, t);
  if (d.structure == Structure::TunnelMouth) return at(Reason::TunnelInWay, t);
  if (d.structure == Structure::Station) return at(Reason::StationInWay, t);
  if (d.structure == Structure::Depot) return at(Reason::DepotInWay, t);
  if (Reason wr = world_in_way(s, t); wr != Reason::None) return at(wr, t);
  if (d.pieces) return at(Reason::TrackInWay, t);
  if (under_bridge(s, t)) return at(Reason::BridgeInWay, t);
  const Axis axis = edge_axis(c.exit);
  if (Reason r = level_piece_ground(s, t, axis); r != Reason::None) return at(r, t);
  Outcome o;
  o.ok = true;
  Depot dp;
  dp.id = s.next_depot;
  dp.tile = t;
  dp.exit = c.exit;
  o.depots_added.push_back(dp);
  o.price.depot = kPriceDepot;
  const Piece piece = axis_piece(axis);
  TileData nd;
  nd.pieces = piece_bit(piece);
  nd.structure = Structure::Depot;
  nd.structure_id = dp.id;
  if (tile_needs_foundation(s, t, nd.pieces)) {
    o.price.foundation += kPriceFoundation;
    o.foundations_added.push_back(t);
  }
  if (d.trees) {
    o.trees_cleared.push_back(t);
    o.price.trees += kPriceTree * d.trees;
  }
  if (d.rocks) {
    o.rocks_cleared.push_back(t);
    o.price.rocks += kPriceRocks;
  }
  clear_field(s, t, nd, o);  // fields (nd is a fresh tile: only the fee and the outcome)
  add_tile_change(o, t);
  if (e) e->tiles.push_back({s.ti(t), nd});
  // the joining pieces on the tile in front of the exit (never on a level crossing: it takes one piece only)
  const TileXY f = across(t, c.exit);
  if (s.in_inner(f)) {
    const TileData& fd = s.td(f);
    const Edge facing = opposite(c.exit);
    if (fd.structure == Structure::None && fd.pieces && !(fd.road & kRoadSides)) {
      PieceMask add = 0;
      for (int pi = 0; pi < kPieceCount; ++pi) {
        const Piece q = Piece(pi);
        if (!piece_touches(q, facing) || has_piece(fd.pieces, q)) continue;
        const Edge other = piece_from(q) == facing ? piece_to(q) : piece_from(q);
        bool track_there = false;
        for (int pj = 0; pj < kPieceCount; ++pj)
          if (has_piece(fd.pieces, Piece(pj)) && piece_touches(Piece(pj), other)) track_there = true;
        if (!track_there) continue;
        const int ha = s.eh(f, piece_from(q)), hb = s.eh(f, piece_to(q));
        if (ha == 0 || hb == 0 || (!is_straight(q) && ha != hb)) continue;
        add = PieceMask(add | piece_bit(q));
        o.pieces_added.push_back({f, q});
        o.price.track += kPricePiece;
      }
      if (add) {
        TileData nf = fd;
        nf.pieces = PieceMask(fd.pieces | add);
        if (!tile_needs_foundation(s, f, fd.pieces) && tile_needs_foundation(s, f, nf.pieces)) {
          o.price.foundation += kPriceFoundation;
          o.foundations_added.push_back(f);
        }
        add_tile_change(o, f);
        if (e) e->tiles.push_back({s.ti(f), nf});
      }
    }
  }
  if (e) {
    e->depots.push_back({dp.id, dp});
    e->next_depot = s.next_depot + 1;
  }
  return o;
}

Outcome plan_remove_depot(const State& s, const RemoveDepot& c, UndoEntry* e) {
  if (!s.in_map(c.tile)) return refused(Reason::OutsideMap);
  const TileData& d = s.td(c.tile);
  if (d.structure != Structure::Depot) return refused(Reason::NoDepot);
  const Depot* dp = s.find_depot(d.structure_id);
  if (!dp) return refused(Reason::NoDepot);
  for (const Train& tr : s.trains)
    if (tr.depot == dp->id) return refused(Reason::VehiclesInDepot);
  if (any_train_on_tile(s, c.tile)) return refused(Reason::TrainInWay);
  Outcome o;
  o.ok = true;
  o.depots_removed.push_back(*dp);
  o.pieces_removed.push_back({c.tile, axis_piece(edge_axis(dp->exit))});
  o.price.removal = kPriceDepotRemove;
  add_tile_change(o, c.tile);
  if (e) {
    TileData nd = d;
    nd.pieces = 0;
    nd.structure = Structure::None;
    nd.structure_id = 0;
    e->tiles.push_back({s.ti(c.tile), nd});
    e->depots.push_back({dp->id, std::nullopt});
    strip_orders(s, OrderKind::Depot, dp->id, e);
  }
  return o;
}

Outcome plan_rename_station(const State& s, const RenameStation& c, UndoEntry* e) {
  const Station* st = s.find_station(c.station);
  if (!st) return refused(Reason::NoStation);
  std::string n = c.name;
  while (!n.empty() && n.front() == ' ') n.erase(n.begin());
  while (!n.empty() && n.back() == ' ') n.pop_back();
  if (n.empty() || n.size() > size_t(kStationNameMax)) return refused(Reason::BadName);
  for (char ch : n)
    if (uint8_t(ch) < 32) return refused(Reason::BadName);
  if (name_used(s, n, st->id)) return refused(Reason::NameTaken);
  Outcome o;
  o.ok = true;
  o.station = st->id;
  if (e) {
    Station ns = *st;
    ns.name = n;
    e->stations.push_back({st->id, ns});
  }
  return o;
}

}  // namespace wb::detail
