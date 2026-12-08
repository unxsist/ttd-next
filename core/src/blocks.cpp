// Blocks, occupancy and signal aspects (docs/rules/14-signals.md, "Blocks", "Block signals and pre-signals").
// Everything here is a cache derived from the saved state (tiles, signals, trains): rebuilt when it is stale, never
// saved. Our own design.
#include <algorithm>

#include "state.h"

namespace wb::detail {

namespace {
constexpr uint32_t kNone = ~0u;

uint64_t node_key(uint32_t ti, uint8_t piece, uint8_t side) { return uint64_t(ti) * 16u + piece * 2u + side; }

struct Dsu {
  std::vector<uint32_t> p;
  uint32_t find(uint32_t a) {
    while (p[a] != a) {
      p[a] = p[p[a]];
      a = p[a];
    }
    return a;
  }
  void join(uint32_t a, uint32_t b) {
    a = find(a);
    b = find(b);
    if (a == b) return;
    if (a < b) p[b] = a;
    else p[a] = b;
  }
};

int32_t node_index(const SigCache& c, uint64_t key) {
  auto it = std::lower_bound(c.node_keys.begin(), c.node_keys.end(), key);
  if (it == c.node_keys.end() || *it != key) return -1;
  return int32_t(it - c.node_keys.begin());
}

uint8_t side_at(Piece p, Edge e) { return piece_from(p) == e ? 0 : 1; }

void bump_gen(SigCache& c) { ++c.gen; }

void mark_busy(const State& s, SigCache& c, uint32_t ti, uint8_t piece, uint32_t train, bool occupied) {
  for (uint8_t side = 0; side < 2; ++side) {
    const uint32_t b = block_of(s, ti, piece, side);
    if (b == kNone) continue;
    ++c.block_busy[b];
    if (occupied && train && (!c.block_train[b] || train < c.block_train[b])) c.block_train[b] = train;
  }
  bump_gen(c);
}

HoldTile& hold_slot(SigCache& c, uint32_t ti) {
  auto it = std::lower_bound(c.hold.begin(), c.hold.end(), ti, [](const HoldTile& h, uint32_t v) { return h.ti < v; });
  if (it == c.hold.end() || it->ti != ti) {
    HoldTile h;
    h.ti = ti;
    it = c.hold.insert(it, h);
  }
  return *it;
}

// Visit the segs the train stands on (head first).
template <class F>
void occupied_segs(const Train& tr, F f) {
  const int64_t len = train_len(tr);
  int64_t back = 0;
  for (size_t i = tr.path.size(); i-- > 0;) {
    const Seg& g = tr.path[i];
    f(g);
    back += (i + 1 == tr.path.size()) ? tr.head_off : seg_len(g);
    if (back >= len) break;
  }
}

void build_blocks(const State& s) {
  SigCache& c = s.sigc;
  c.node_keys.clear();
  c.node_block.clear();
  c.dirs.clear();
  // nodes: two per piece (its two ends)
  for (uint32_t ti = 0; ti < uint32_t(s.tiles.size()); ++ti) {
    const PieceMask m = s.tiles[ti].pieces;
    if (!m) continue;
    for (uint8_t p = 0; p < kPieceCount; ++p)
      if (has_piece(m, Piece(p))) {
        c.node_keys.push_back(node_key(ti, p, 0));
        c.node_keys.push_back(node_key(ti, p, 1));
      }
  }
  const uint32_t n = uint32_t(c.node_keys.size());
  Dsu d;
  d.p.resize(n);
  for (uint32_t i = 0; i < n; ++i) d.p[i] = i;
  auto idx = [&](uint32_t ti, uint8_t p, uint8_t side) { return node_index(c, node_key(ti, p, side)); };
  for (uint32_t ti = 0; ti < uint32_t(s.tiles.size()); ++ti) {
    const PieceMask m = s.tiles[ti].pieces;
    if (!m) continue;
    const TileXY t = s.txy(ti);
    for (uint8_t p = 0; p < kPieceCount; ++p) {
      if (!has_piece(m, Piece(p))) continue;
      const int32_t a0 = idx(ti, p, 0), a1 = idx(ti, p, 1);
      // a piece without a signal is one place; a signal piece borders two blocks
      if (!s.sigs.count(sig_key(ti, p))) d.join(uint32_t(a0), uint32_t(a1));
      // pieces that touch or cross on the tile
      for (uint8_t q = uint8_t(p + 1); q < kPieceCount; ++q)
        if (has_piece(m, Piece(q)) && pieces_conflict(Piece(p), Piece(q))) d.join(uint32_t(a0), uint32_t(idx(ti, q, 0)));
      // across the two edges of the piece (each pair once: from the W or S tile's side, i.e. edges E and N)
      for (uint8_t side = 0; side < 2; ++side) {
        const Edge e = side == 0 ? piece_from(Piece(p)) : piece_to(Piece(p));
        if (e != Edge::E && e != Edge::N) continue;
        if (!edge_joins(s, t, e)) continue;
        const TileXY nt = across(t, e);
        if (!s.in_map(nt)) continue;
        const uint32_t nti = s.ti(nt);
        const PieceMask nm = s.tiles[nti].pieces;
        if (!nm || !edge_joins(s, nt, opposite(e))) continue;
        for (uint8_t q = 0; q < kPieceCount; ++q)
          if (has_piece(nm, Piece(q)) && piece_touches(Piece(q), opposite(e)))
            d.join(uint32_t(side == 0 ? a0 : a1), uint32_t(idx(nti, q, side_at(Piece(q), opposite(e)))));
      }
    }
  }
  // bridges and tunnels join their two ends
  for (const Bridge& b : s.bridges) {
    const uint8_t p = uint8_t(axis_piece(b.axis));
    const int32_t x = idx(s.ti(b.a), p, 0), y = idx(s.ti(b.b), p, 0);
    if (x >= 0 && y >= 0) d.join(uint32_t(x), uint32_t(y));
  }
  for (const Tunnel& tu : s.tunnels) {
    const uint8_t p = uint8_t(axis_piece(tu.axis));
    const int32_t x = idx(s.ti(tu.a), p, 0), y = idx(s.ti(tu.b), p, 0);
    if (x >= 0 && y >= 0) d.join(uint32_t(x), uint32_t(y));
  }
  // compact the roots into block numbers (in node order: deterministic)
  std::vector<uint32_t> root_block(n, kNone);
  c.node_block.assign(n, 0);
  c.blocks = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t r = d.find(i);
    if (root_block[r] == kNone) root_block[r] = c.blocks++;
    c.node_block[i] = root_block[r];
  }
  c.block_pbs.assign(c.blocks, 0);
  c.block_exits.assign(c.blocks, {});
  for (const auto& [key, sd] : s.sigs) {
    const uint32_t ti = key / 8u;
    const uint8_t p = uint8_t(key % 8u);
    const int32_t f = idx(ti, p, 0), t2 = idx(ti, p, 1);
    if (f < 0 || t2 < 0) continue;
    const uint32_t bf = c.node_block[uint32_t(f)], bt = c.node_block[uint32_t(t2)];
    if (is_path_signal(SignalKind(sd.kind))) {
      c.block_pbs[bf] = 1;
      c.block_pbs[bt] = 1;
    }
    for (uint8_t dir = 0; dir < 2; ++dir) {
      if (!(sd.dirs & (1u << dir))) continue;
      SigDir sdir;
      sdir.key = ti * 16u + p * 2u + dir;
      sdir.kind = sd.kind;
      sdir.into = dir == 0 ? bt : bf;
      sdir.outof = dir == 0 ? bf : bt;
      c.dirs.push_back(sdir);
    }
  }
  std::sort(c.dirs.begin(), c.dirs.end(), [](const SigDir& a, const SigDir& b) { return a.key < b.key; });
  for (uint32_t i = 0; i < uint32_t(c.dirs.size()); ++i) {
    const SignalKind k = SignalKind(c.dirs[i].kind);
    if (k == SignalKind::Exit || k == SignalKind::Combo) c.block_exits[c.dirs[i].outof].push_back(i);
  }
  c.aspect_gen.assign(c.dirs.size(), 0);
  c.aspect.assign(c.dirs.size(), 0);
  c.built = true;
  c.occ_tick = ~0ull;  // the occupancy needs the new block numbers
}

void build_occupancy(const State& s) {
  SigCache& c = s.sigc;
  c.hold.clear();
  c.block_busy.assign(c.blocks, 0);
  c.block_train.assign(c.blocks, 0);
  for (const Train& tr : s.trains) {
    if (tr.path.empty()) continue;
    occupied_segs(tr, [&](const Seg& g) {
      seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
        HoldTile& h = hold_slot(c, ti);
        if (!h.occ[p] || tr.id < h.occ[p]) h.occ[p] = tr.id;
        mark_busy(s, c, ti, p, tr.id, true);
      });
    });
    for (int32_t i = 0; i < tr.res_n; ++i) {
      const size_t k = size_t(tr.res_at + i);
      if (k >= tr.ahead.size()) break;
      const Seg& g = tr.ahead[k];
      seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
        HoldTile& h = hold_slot(c, ti);
        h.res[p] = tr.id;
        if (g.rev) h.res_back |= uint8_t(1u << p);
        else h.res_back &= uint8_t(~(1u << p));
        mark_busy(s, c, ti, p, tr.id, false);
      });
    }
  }
  bump_gen(c);  // aspects worked out before are stale even when nothing is held now
  c.occ_tick = s.tick;
  c.occ_rev = s.revision;
}

}  // namespace

bool pieces_conflict(Piece a, Piece b) {
  if (a == b) return true;
  const bool par = (a == Piece::SW && b == Piece::NE) || (a == Piece::NE && b == Piece::SW) ||
                   (a == Piece::SE && b == Piece::NW) || (a == Piece::NW && b == Piece::SE);
  return !par;
}

void ensure_blocks(const State& s) {
  if (!s.sigc.built) build_blocks(s);
}

void ensure_occupancy(const State& s) {
  ensure_blocks(s);
  if (s.sigc.occ_tick != s.tick || s.sigc.occ_rev != s.revision) build_occupancy(s);
}

uint32_t block_of(const State& s, uint32_t ti, uint8_t piece, uint8_t side) {
  const int32_t i = node_index(s.sigc, node_key(ti, piece, side));
  return i < 0 ? kNone : s.sigc.node_block[uint32_t(i)];
}

uint32_t seg_block_in(const State& s, const Seg& g) {
  uint32_t b = kNone;
  if (g.worm) {
    seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
      if (b == kNone) b = block_of(s, ti, p, 0);
    });
    return b;
  }
  // the end it leaves through
  return block_of(s, s.ti({g.x, g.y}), g.piece, g.rev ? 0 : 1);
}

bool block_busy(const State& s, uint32_t b) { return b < s.sigc.block_busy.size() && s.sigc.block_busy[b] > 0; }

int32_t find_dir(const State& s, uint32_t ti, uint8_t piece, uint8_t dir) {
  const SigCache& c = s.sigc;
  const uint32_t key = ti * 16u + piece * 2u + dir;
  auto it = std::lower_bound(c.dirs.begin(), c.dirs.end(), key, [](const SigDir& a, uint32_t v) { return a.key < v; });
  if (it == c.dirs.end() || it->key != key) return -1;
  return int32_t(it - c.dirs.begin());
}

const HoldTile* hold_at(const State& s, uint32_t ti) {
  const SigCache& c = s.sigc;
  auto it = std::lower_bound(c.hold.begin(), c.hold.end(), ti, [](const HoldTile& h, uint32_t v) { return h.ti < v; });
  if (it == c.hold.end() || it->ti != ti) return nullptr;
  return &*it;
}

namespace {
// Aspect with a guard against combo chains that loop (in progress counts as red).
uint8_t aspect_of(const State& s, uint32_t i, int depth) {
  SigCache& c = s.sigc;
  if (c.aspect_gen[i] == c.gen) return c.aspect[i];
  const SigDir& d = c.dirs[i];
  const SignalKind k = SignalKind(d.kind);
  uint8_t a = 0;
  if (is_path_signal(k)) {
    // green while a train's reservation runs through it, the way it faces
    const uint32_t ti = d.key / 16u;
    const uint8_t p = uint8_t((d.key / 2u) % 8u), dir = uint8_t(d.key % 2u);
    const HoldTile* h = hold_at(s, ti);
    a = (h && h->res[p] && (((h->res_back >> p) & 1u) == dir)) ? 1 : 0;
  } else if (!block_busy(s, d.into)) {
    a = 1;
    if ((k == SignalKind::Entry || k == SignalKind::Combo) && depth < 32) {
      c.aspect_gen[i] = c.gen;  // in progress: red (a loop of combos)
      c.aspect[i] = 0;
      const std::vector<uint32_t>& ex = c.block_exits[d.into];
      bool any = false, green = false;
      for (uint32_t j : ex) {
        if (c.dirs[j].key / 2u == d.key / 2u) continue;  // a two-way combo: not its own other direction
        any = true;
        if (aspect_of(s, j, depth + 1)) {
          green = true;
          break;
        }
      }
      if (any && !green) a = 0;
    }
  }
  c.aspect_gen[i] = c.gen;
  c.aspect[i] = a;
  return a;
}
}  // namespace

Aspect dir_aspect(const State& s, uint32_t dir_index) {
  ensure_occupancy(s);
  if (dir_index >= s.sigc.dirs.size()) return Aspect::Red;
  return aspect_of(s, dir_index, 0) ? Aspect::Green : Aspect::Red;
}

void hold_occupy(const State& s, const Seg& g, uint32_t train) {
  SigCache& c = s.sigc;
  if (!c.built || c.occ_tick != s.tick || c.occ_rev != s.revision) return;  // stale anyway: rebuilt when next needed
  seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
    HoldTile& h = hold_slot(c, ti);
    if (!h.occ[p] || train < h.occ[p]) h.occ[p] = train;
    mark_busy(s, c, ti, p, train, true);
  });
}

void hold_reserve(const State& s, const Seg& g, uint32_t train) {
  SigCache& c = s.sigc;
  seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
    HoldTile& h = hold_slot(c, ti);
    h.res[p] = train;
    if (g.rev) h.res_back |= uint8_t(1u << p);
    else h.res_back &= uint8_t(~(1u << p));
    mark_busy(s, c, ti, p, train, false);
  });
}

uint32_t seg_held_by(const State& s, const Seg& g, uint32_t train, bool* reserved_only) {
  uint32_t by = 0;
  bool res_only = true;
  seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
    if (by) return;
    const HoldTile* h = hold_at(s, ti);
    if (!h) return;
    for (uint8_t q = 0; q < kPieceCount; ++q) {
      if (!pieces_conflict(Piece(p), Piece(q))) continue;
      if (h->occ[q] && h->occ[q] != train) {
        by = h->occ[q];
        res_only = false;
        return;
      }
      if (h->res[q] && h->res[q] != train) {
        by = h->res[q];
        return;
      }
    }
  });
  if (reserved_only) *reserved_only = by && res_only;
  return by;
}

bool seg_held_by_any(const State& s, const Seg& g, const std::vector<uint32_t>& trains) {
  bool hit = false;
  auto in = [&](uint32_t id) { return id && std::binary_search(trains.begin(), trains.end(), id); };
  seg_pieces(s, g, [&](uint32_t ti, uint8_t p) {
    if (hit) return;
    const HoldTile* h = hold_at(s, ti);
    if (!h) return;
    for (uint8_t q = 0; q < kPieceCount && !hit; ++q)
      if (pieces_conflict(Piece(p), Piece(q)) && (in(h->occ[q]) || in(h->res[q]))) hit = true;
  });
  return hit;
}

}  // namespace wb::detail
