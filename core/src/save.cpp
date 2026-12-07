// save() / load(): the game state as little-endian bytes. Format "WBS1", version 2 (1b: stations, depots, vehicles,
// orders). No undo history. Version 1 (1a) saves are not read.
#include <algorithm>
#include <cstring>
#include <string>

#include "state.h"

namespace wb::detail {

namespace {
constexpr uint32_t kVersion = 2;

struct Writer {
  std::vector<uint8_t> b;
  void u8(uint32_t v) { b.push_back(uint8_t(v)); }
  void u32(uint32_t v) {
    for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i)));
  }
  void i32(int32_t v) { u32(uint32_t(v)); }
  void u64(uint64_t v) {
    for (int i = 0; i < 8; ++i) b.push_back(uint8_t(v >> (8 * i)));
  }
};

struct Reader {
  const uint8_t* p;
  size_t n, at = 0;
  bool bad = false;
  bool need(size_t k) {
    if (at + k > n) bad = true;
    return !bad;
  }
  uint32_t u8() { return need(1) ? p[at++] : 0; }
  uint32_t u32() {
    if (!need(4)) return 0;
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) v |= uint32_t(p[at++]) << (8 * i);
    return v;
  }
  int32_t i32() { return int32_t(u32()); }
  uint64_t u64() {
    if (!need(8)) return 0;
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) v |= uint64_t(p[at++]) << (8 * i);
    return v;
  }
};

void put_tile(Writer& w, TileXY t) {
  w.i32(t.x);
  w.i32(t.y);
}
TileXY get_tile(Reader& r) {
  TileXY t;
  t.x = r.i32();
  t.y = r.i32();
  return t;
}

void put_seg(Writer& w, const Seg& g) {
  w.i32(g.x);
  w.i32(g.y);
  w.u8(g.piece);
  w.u8(g.rev);
  w.u8(g.worm);
  w.u8(g.edge);
  w.i32(g.tiles);
}
Seg get_seg(Reader& r) {
  Seg g;
  g.x = r.i32();
  g.y = r.i32();
  g.piece = uint8_t(r.u8());
  g.rev = uint8_t(r.u8());
  g.worm = uint8_t(r.u8());
  g.edge = uint8_t(r.u8());
  g.tiles = r.i32();
  if (g.piece >= kPieceCount || g.edge > 3 || g.rev > 1 || g.worm > 2 || g.tiles < 0 || g.tiles > kMaxMapSide) r.bad = true;
  return g;
}

void put_str(Writer& w, const std::string& v) {
  w.u32(uint32_t(v.size()));
  for (char c : v) w.u8(uint8_t(c));
}
std::string get_str(Reader& r) {
  const uint32_t n = r.u32();
  std::string v;
  if (n > 1024 || !r.need(n)) {
    r.bad = true;
    return v;
  }
  for (uint32_t i = 0; i < n; ++i) v.push_back(char(r.u8()));
  return v;
}
}  // namespace

std::vector<uint8_t> save_state(const State& s) {
  Writer w;
  w.b.reserve(64 + s.heights.size() + 2 * s.tiles.size());
  w.u8('W');
  w.u8('B');
  w.u8('S');
  w.u8('1');
  w.u32(kVersion);
  w.u32(uint32_t(s.w));
  w.u32(uint32_t(s.h));
  w.u64(s.seed);
  w.u64(s.tick);
  w.u8((s.settings.allow_90 ? 1 : 0) | (s.settings.adjust_land ? 0 : 2));  // bit 1: land adjusts off
  w.u8(s.settings.stop_only_where_ordered ? 1 : 0);
  for (uint64_t v : s.rng.s) w.u64(v);
  for (int8_t h : s.heights) w.u8(uint8_t(h));
  for (const TileData& d : s.tiles) {
    w.u8(uint32_t(d.pieces) | (d.structure != Structure::None ? 64u : 0u));
    w.u8(uint32_t(d.trees) | (uint32_t(d.tree_kind) << 4));
    if (d.structure != Structure::None) {
      w.u8(uint8_t(d.structure));
      w.u32(d.structure_id);
    }
  }
  w.u32(uint32_t(s.bridges.size()));
  for (const Bridge& b : s.bridges) {
    w.u32(b.id);
    put_tile(w, b.a);
    put_tile(w, b.b);
    w.u8(uint8_t(b.axis));
    w.u8(b.deck);
    w.u8(b.ramp_a ? 1 : 0);
    w.u8(b.ramp_b ? 1 : 0);
  }
  w.u32(uint32_t(s.tunnels.size()));
  for (const Tunnel& t : s.tunnels) {
    w.u32(t.id);
    put_tile(w, t.a);
    put_tile(w, t.b);
    w.u8(uint8_t(t.axis));
    w.u8(t.level);
  }
  w.u32(uint32_t(s.trains.size()));
  for (const Train& tr : s.trains) {
    w.u32(tr.id);
    w.u32(uint32_t(tr.vehicles.size()));
    for (uint8_t v : tr.vehicles) w.u8(v);
    w.i32(tr.head_off);
    w.i32(tr.speed);
    w.i32(tr.wait);
    w.u8(tr.dead_end);
    w.u32(uint32_t(tr.path.size()));
    for (const Seg& g : tr.path) put_seg(w, g);
    w.u32(uint32_t(tr.ahead.size()));
    for (const Seg& g : tr.ahead) put_seg(w, g);
    w.u32(tr.depot);
    w.u32(tr.depot_seq);
    w.u8(tr.stopped);
    w.u32(uint32_t(tr.orders.size()));
    for (const Order& o : tr.orders) {
      w.u8(uint8_t(o.kind));
      w.u32(o.target);
      w.u8(o.non_stop ? 1 : 0);
    }
    w.i32(tr.cur);
    w.i32(tr.stand);
    w.u32(tr.at_station);
    w.u32(tr.last_station);
    w.u32(tr.send_depot);
    w.u8(tr.lost);
    w.u32(tr.stops);
    w.u32(tr.travelled);
    w.u64(tr.route_net);
  }
  w.u32(uint32_t(s.stations.size()));
  for (const Station& st : s.stations) {
    w.u32(st.id);
    put_str(w, st.name);
  }
  w.u32(uint32_t(s.depots.size()));
  for (const Depot& d : s.depots) {
    w.u32(d.id);
    put_tile(w, d.tile);
    w.u8(uint8_t(d.exit));
  }
  w.u32(s.next_bridge);
  w.u32(s.next_tunnel);
  w.u32(s.next_train);
  w.u32(s.next_station);
  w.u32(s.next_depot);
  w.u32(s.depot_seq);
  // world: only when an option is on (a map without options saves exactly as before)
  if (s.opts.towns || s.opts.rivers) {
    // fields: 'WLD2' with the fields option and each tile's field (a map without fields saves 'WLD1' as before)
    const bool f = s.opts.fields;
    w.u8('W');
    w.u8('L');
    w.u8('D');
    w.u8(f ? '2' : '1');
    w.u8((s.opts.towns ? 1u : 0u) | (s.opts.rivers ? 2u : 0u) | (f ? 4u : 0u));
    uint32_t n = 0;
    for (const TileData& d : s.tiles) n += d.world_empty() ? 0u : 1u;
    w.u32(n);
    for (uint32_t i = 0; i < uint32_t(s.tiles.size()); ++i) {
      const TileData& d = s.tiles[i];
      if (d.world_empty()) continue;
      w.u32(i);
      w.u8(d.river);
      w.u8(d.rocks);
      w.u8(d.road);
      w.u8(d.house);
      w.u8(d.house_info);
      w.u8(d.variant);
      w.u32(d.town);
      if (f) {
        w.u8(d.field);
        w.u32(d.field_block);
      }
    }
    w.u32(uint32_t(s.towns.size()));
    for (const Town& tw : s.towns) {
      w.u32(tw.id);
      put_str(w, tw.name);
      put_tile(w, tw.centre);
      w.u8(uint8_t(tw.size));
      w.u32(tw.houses);
      put_tile(w, tw.lo);
      put_tile(w, tw.hi);
    }
  }
  save_signals(s, w.b);  // 1c: the SIG1 block, only when there is anything (signals.cpp)
  save_chain(s, w.b);    // 2a: the CHN1 block, only when anything is not default (chain.cpp)
  save_age(s, w.b);      // 2b: the AGE1 block, only on a map with the first age (age.cpp); 3: AGE3
  save_bridges(s, w.b);  // 3: the BRG1 block, only when a viaduct stands (age2.cpp)
  save_map_works(s, w.b);  // 3b: the WKS1 block, only on a works map (mapworks.cpp)
  save_demand(s, w.b);     // 3d: the DMD2 block, only on a demand map (demand.cpp)
  return std::move(w.b);
}

bool load_state(State& s, const uint8_t* data, size_t size) {
  Reader r{data, size};
  if (r.u8() != 'W' || r.u8() != 'B' || r.u8() != 'S' || r.u8() != '1') return false;
  if (r.u32() != kVersion) return false;
  const uint32_t w = r.u32(), h = r.u32();
  if (r.bad || w < uint32_t(kMinMapSide) || h < uint32_t(kMinMapSide) || w > uint32_t(kMaxMapSide) ||
      h > uint32_t(kMaxMapSide))
    return false;
  State n;
  n.w = int(w);
  n.h = int(h);
  n.seed = r.u64();
  n.tick = r.u64();
  {
    const uint32_t b = r.u8();
    n.settings.allow_90 = (b & 1) != 0;
    n.settings.adjust_land = (b & 2) == 0;  // land adjusts: saves from before read as on
  }
  n.settings.stop_only_where_ordered = r.u8() != 0;
  for (uint64_t& v : n.rng.s) v = r.u64();
  n.heights.resize(size_t(w + 1) * size_t(h + 1));
  if (!r.need(n.heights.size())) return false;
  for (int8_t& v : n.heights) {
    v = int8_t(r.u8());
    if (v < 0 || v > kMaxLevel) return false;
  }
  n.tiles.resize(size_t(w) * size_t(h));
  for (TileData& d : n.tiles) {
    const uint32_t a = r.u8(), b = r.u8();
    d.pieces = PieceMask(a & 63);
    d.trees = uint8_t(b & 15);
    d.tree_kind = uint8_t(b >> 4);
    if (a & 64) {
      d.structure = Structure(r.u8());
      d.structure_id = r.u32();
      if (d.structure == Structure::None || uint8_t(d.structure) > 5) return false;
    }
    if ((a & 128) || d.trees > kMaxTreesPerTile || d.tree_kind > 3) return false;
  }
  const uint32_t nb = r.u32();
  if (r.bad || nb > w * h) return false;
  for (uint32_t i = 0; i < nb && !r.bad; ++i) {
    Bridge b;
    b.id = r.u32();
    b.a = get_tile(r);
    b.b = get_tile(r);
    b.axis = Axis(r.u8() & 1);
    b.deck = uint8_t(r.u8());
    b.ramp_a = r.u8() != 0;
    b.ramp_b = r.u8() != 0;
    if (!n.in_map(b.a) || !n.in_map(b.b)) return false;
    n.bridges.push_back(b);
  }
  const uint32_t nt = r.u32();
  if (r.bad || nt > w * h) return false;
  for (uint32_t i = 0; i < nt && !r.bad; ++i) {
    Tunnel t;
    t.id = r.u32();
    t.a = get_tile(r);
    t.b = get_tile(r);
    t.axis = Axis(r.u8() & 1);
    t.level = uint8_t(r.u8());
    if (!n.in_map(t.a) || !n.in_map(t.b)) return false;
    n.tunnels.push_back(t);
  }
  const uint32_t ntr = r.u32();
  if (r.bad || ntr > 4096) return false;
  for (uint32_t i = 0; i < ntr && !r.bad; ++i) {
    Train tr;
    tr.id = r.u32();
    const uint32_t nv = r.u32();
    if (r.bad || nv == 0 || nv > uint32_t(kWagonsLong + 2)) return false;  // 3: an engine, its tender, 22 wagons
    for (uint32_t k = 0; k < nv; ++k) {
      const uint32_t v = r.u8();
      if (v >= uint32_t(kVehicleKindCount)) return false;
      tr.vehicles.push_back(uint8_t(v));
    }
    tr.head_off = r.i32();
    tr.speed = r.i32();
    tr.wait = r.i32();
    tr.dead_end = uint8_t(r.u8());
    const uint32_t np = r.u32();
    if (r.bad || np > 4096) return false;
    for (uint32_t k = 0; k < np && !r.bad; ++k) tr.path.push_back(get_seg(r));
    const uint32_t na = r.u32();
    if (r.bad || na > 4096) return false;
    for (uint32_t k = 0; k < na && !r.bad; ++k) tr.ahead.push_back(get_seg(r));
    for (const Seg& g : tr.path)
      if (!n.in_map({g.x, g.y})) return false;
    for (const Seg& g : tr.ahead)
      if (!n.in_map({g.x, g.y})) return false;
    tr.depot = r.u32();
    tr.depot_seq = r.u32();
    tr.stopped = uint8_t(r.u8());
    const uint32_t no = r.u32();
    if (r.bad || no > uint32_t(kMaxOrders)) return false;
    for (uint32_t k = 0; k < no && !r.bad; ++k) {
      Order o;
      o.kind = OrderKind(r.u8() & 1);
      o.target = r.u32();
      o.non_stop = r.u8() != 0;
      tr.orders.push_back(o);
    }
    tr.cur = r.i32();
    tr.stand = r.i32();
    tr.at_station = r.u32();
    tr.last_station = r.u32();
    tr.send_depot = r.u32();
    tr.lost = uint8_t(r.u8());
    tr.stops = r.u32();
    tr.travelled = r.u32();
    tr.route_net = r.u64();
    if (tr.path.empty() != (tr.depot != 0) || tr.cur < 0 || (tr.cur > 0 && tr.cur >= int32_t(tr.orders.size())))
      return false;
    n.trains.push_back(std::move(tr));
  }
  const uint32_t ns = r.u32();
  if (r.bad || ns > w * h) return false;
  for (uint32_t i = 0; i < ns && !r.bad; ++i) {
    Station st;
    st.id = r.u32();
    st.name = get_str(r);
    n.stations.push_back(std::move(st));
  }
  const uint32_t nd = r.u32();
  if (r.bad || nd > w * h) return false;
  for (uint32_t i = 0; i < nd && !r.bad; ++i) {
    Depot d;
    d.id = r.u32();
    d.tile = get_tile(r);
    d.exit = Edge(r.u8() & 3);
    if (!n.in_map(d.tile)) return false;
    n.depots.push_back(d);
  }
  n.next_bridge = r.u32();
  n.next_tunnel = r.u32();
  n.next_train = r.u32();
  n.next_station = r.u32();
  n.next_depot = r.u32();
  n.depot_seq = r.u32();
  if (r.bad) return false;
  if (r.at != r.n && data[r.at] == 'W') {  // world
    if (r.u8() != 'W' || r.u8() != 'L' || r.u8() != 'D') return false;
    const uint32_t ver = r.u8();
    if (ver != '1' && ver != '2') return false;
    const uint32_t o = r.u8();
    n.opts.towns = (o & 1) != 0;
    n.opts.rivers = (o & 2) != 0;
    n.opts.fields = (o & 4) != 0;
    if (!(o & 3) || (o & ~7u) || n.opts.fields != (ver == '2')) return false;
    const uint32_t cnt = r.u32();
    if (r.bad || cnt > w * h) return false;
    for (uint32_t k = 0; k < cnt && !r.bad; ++k) {
      const uint32_t i = r.u32();
      if (i >= w * h) return false;
      TileData& d = n.tiles[i];
      d.river = uint8_t(r.u8());
      d.rocks = uint8_t(r.u8());
      d.road = uint8_t(r.u8());
      d.house = uint8_t(r.u8());
      d.house_info = uint8_t(r.u8());
      d.variant = uint8_t(r.u8());
      const uint32_t town = r.u32();
      if (town > 0xffff || d.rocks > 3 || d.house > kHouseKindCount || (d.road & 0xe0)) return false;
      d.town = uint16_t(town);
      if (n.opts.fields) {
        d.field = uint8_t(r.u8());
        const uint32_t blk = r.u32();
        if (blk > 0xffff || (d.field & 0x80) || (d.field & kFieldCrop) > kFieldCropCount || (!d.field) != (!blk))
          return false;
        d.field_block = uint16_t(blk);
      }
    }
    const uint32_t ntw = r.u32();
    if (r.bad || ntw > w * h) return false;
    for (uint32_t k = 0; k < ntw && !r.bad; ++k) {
      Town tw;
      tw.id = r.u32();
      tw.name = get_str(r);
      tw.centre = get_tile(r);
      tw.size = TownSize(std::min<uint32_t>(r.u8(), 3));
      tw.houses = r.u32();
      tw.lo = get_tile(r);
      tw.hi = get_tile(r);
      if (!n.in_map(tw.centre) || !n.in_map(tw.lo) || !n.in_map(tw.hi)) return false;
      n.towns.push_back(std::move(tw));
    }
  }
  if (!r.bad && r.at != r.n && data[r.at] == 'S' && !load_signals(n, data, size, r.at)) return false;  // 1c
  if (!r.bad && r.at != r.n && data[r.at] == 'C' && !load_chain(n, data, size, r.at)) return false;    // 2a
  if (!r.bad && r.at != r.n && data[r.at] == 'A' && !load_age(n, data, size, r.at)) return false;      // 2b
  if (!r.bad && r.at != r.n && data[r.at] == 'B' && !load_bridges(n, data, size, r.at)) return false;  // 3
  if (!r.bad && r.at != r.n && data[r.at] == 'W' && !load_map_works(n, data, size, r.at)) return false;  // 3b
  if (!r.bad && r.at != r.n && data[r.at] == 'D' && !load_demand(n, data, size, r.at)) return false;     // 3d
  // 3b: a works map keeps its research list's slots (Founding is node 22 in either age)
  if (n.opts.works && !n.nodes.empty() && n.nodes.size() != research_node_count(n)) return false;
  if (!n.opts.works && n.opts.mines && n.age >= 2 && n.nodes.size() != research_node_count(n)) return false;
  if (r.bad || r.at != r.n) return false;
  s = std::move(n);
  return true;
}

}  // namespace wb::detail
