// save() / load(): the game state as little-endian bytes. Format "WBS1", version 1. No undo history.
#include <cstring>

#include "state.h"

namespace wb::detail {

namespace {
constexpr uint32_t kVersion = 1;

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
  if (g.piece >= kPieceCount || g.edge > 3 || g.rev > 1 || g.worm > 1 || g.tiles < 0 || g.tiles > kMaxMapSide) r.bad = true;
  return g;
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
  w.u8(s.settings.allow_90 ? 1 : 0);
  for (uint64_t v : s.rng.s) w.u64(v);
  for (int8_t h : s.heights) w.u8(uint8_t(h));
  for (const TileData& d : s.tiles) {
    w.u8(uint32_t(d.pieces) | (uint32_t(d.structure) << 6));
    w.u8(uint32_t(d.trees) | (uint32_t(d.tree_kind) << 4));
    if (d.structure != Structure::None) w.u32(d.structure_id);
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
    w.u8(tr.set);
    w.i32(tr.head_off);
    w.i32(tr.speed);
    w.i32(tr.wait);
    w.u8(tr.dead_end);
    w.u32(uint32_t(tr.path.size()));
    for (const Seg& g : tr.path) put_seg(w, g);
    w.u32(uint32_t(tr.ahead.size()));
    for (const Seg& g : tr.ahead) put_seg(w, g);
  }
  w.u32(s.next_bridge);
  w.u32(s.next_tunnel);
  w.u32(s.next_train);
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
  n.settings.allow_90 = r.u8() != 0;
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
    d.structure = Structure(a >> 6);
    d.trees = uint8_t(b & 15);
    d.tree_kind = uint8_t(b >> 4);
    if (d.structure != Structure::None) d.structure_id = r.u32();
    if (d.trees > kMaxTreesPerTile || d.tree_kind > 3 || uint8_t(d.structure) > 2) return false;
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
    tr.set = uint8_t(r.u8());
    tr.head_off = r.i32();
    tr.speed = r.i32();
    tr.wait = r.i32();
    tr.dead_end = uint8_t(r.u8());
    const uint32_t np = r.u32();
    if (r.bad || np == 0 || np > 4096) return false;
    for (uint32_t k = 0; k < np && !r.bad; ++k) tr.path.push_back(get_seg(r));
    const uint32_t na = r.u32();
    if (r.bad || na > 4096) return false;
    for (uint32_t k = 0; k < na && !r.bad; ++k) tr.ahead.push_back(get_seg(r));
    for (const Seg& g : tr.path)
      if (!n.in_map({g.x, g.y})) return false;
    for (const Seg& g : tr.ahead)
      if (!n.in_map({g.x, g.y})) return false;
    n.trains.push_back(std::move(tr));
  }
  n.next_bridge = r.u32();
  n.next_tunnel = r.u32();
  n.next_train = r.u32();
  if (r.bad || r.at != r.n) return false;
  s = std::move(n);
  return true;
}

}  // namespace wb::detail
