// Shared rule helpers: shapes, foundations, piece heights, joins and continuations, line steps (docs/rules/01-03).
#include <algorithm>

#include "state.h"

namespace wb::detail {

TileShape shape_of(const State& s, TileXY t) {
  int c[4];
  for (int i = 0; i < 4; ++i) c[i] = s.ch(t, Corner(i));
  const int base = std::min(std::min(c[0], c[1]), std::min(c[2], c[3]));
  TileShape r;
  r.base = uint8_t(base);
  for (int i = 0; i < 4; ++i) {
    if (c[i] > base) r.raised |= uint8_t(1 << i);
    if (c[i] >= base + 2) r.steep = true;
  }
  return r;
}

bool piece_on_ground(const State& s, TileXY t, Piece p) {
  // each of its edges level: both corners of each edge at one height (for a corner piece the shared corner makes
  // that its three corners level)
  const Edge ea = piece_from(p), eb = piece_to(p);
  if (s.ch(t, edge_corner(ea, 0)) != s.ch(t, edge_corner(ea, 1))) return false;
  if (s.ch(t, edge_corner(eb, 0)) != s.ch(t, edge_corner(eb, 1))) return false;
  return true;
}

bool tile_needs_foundation(const State& s, TileXY t, PieceMask pieces) {
  for (int i = 0; i < kPieceCount; ++i)
    if (has_piece(pieces, Piece(i)) && !piece_on_ground(s, t, Piece(i))) return true;
  return false;
}

// The edge of a bridge head or tunnel mouth that joins the map's track (away from the span / out of the hill).
static Edge outer_edge(const State& s, TileXY t) {
  const TileData& d = s.td(t);
  if (d.structure == Structure::BridgeHead) {
    const Bridge* b = s.find_bridge(d.structure_id);
    const bool is_a = b && b->a == t;
    if (b && b->axis == Axis::Y) return is_a ? Edge::S : Edge::N;
    return is_a ? Edge::W : Edge::E;
  }
  const Tunnel* tu = s.find_tunnel(d.structure_id);
  const bool is_a = tu && tu->a == t;
  if (tu && tu->axis == Axis::Y) return is_a ? Edge::S : Edge::N;
  return is_a ? Edge::W : Edge::E;
}

// The outer edge of a head as built: a ramp head lies flat one below the deck, a level head's outer edge is at the deck
// (the same as the land for a head that fits it; a head on a foundation stands on the foundation's top)
int bridge_head_outer(const State& s, TileXY t) {
  const TileData& d = s.td(t);
  const Bridge* b = s.find_bridge(d.structure_id);
  if (!b) return s.eh(t, outer_edge(s, t));
  const bool ramp = b->a == t ? b->ramp_a : b->ramp_b;
  return ramp ? b->deck - 1 : b->deck;
}

void piece_heights(const State& s, TileXY t, Piece p, int& h_from, int& h_to) {
  const TileData& d = s.td(t);
  if (d.structure == Structure::BridgeHead) {
    const Bridge* b = s.find_bridge(d.structure_id);
    const Edge out = outer_edge(s, t);
    const int deck = b ? b->deck : 0;
    const int outer = bridge_head_outer(s, t);
    if (piece_from(p) == out) {
      h_from = outer;
      h_to = deck;
    } else {
      h_from = deck;
      h_to = outer;
    }
    return;
  }
  if (d.structure == Structure::TunnelMouth) {
    const Tunnel* tu = s.find_tunnel(d.structure_id);
    h_from = h_to = tu ? tu->level : 0;
    return;
  }
  h_from = s.eh(t, piece_from(p));
  h_to = s.eh(t, piece_to(p));
}

bool edge_joins(const State& s, TileXY t, Edge e) {
  const TileData& d = s.td(t);
  if (d.structure == Structure::None || d.structure == Structure::Station) return true;
  if (d.structure == Structure::Depot) {
    const Depot* dp = s.find_depot(d.structure_id);
    return dp && dp->exit == e;
  }
  return outer_edge(s, t) == e;
}

void continuations(const State& s, TileXY t, Edge e, Dir8 heading_in, std::vector<Seg>& out) {
  const TileXY n = across(t, e);
  if (!s.in_map(n)) return;
  const Edge en = opposite(e);
  if (!edge_joins(s, n, en)) return;
  const PieceMask m = s.td(n).pieces;
  for (int i = 0; i < kPieceCount; ++i) {
    const Piece q = Piece(i);
    if (!has_piece(m, q) || !piece_touches(q, en)) continue;
    const bool rev = piece_from(q) != en;
    const int turn = (int(piece_heading(q, rev)) - int(heading_in)) & 7;
    if ((turn == 2 || turn == 6) && !s.settings.allow_90) continue;
    Seg g;
    g.x = n.x;
    g.y = n.y;
    g.piece = uint8_t(q);
    g.rev = rev ? 1 : 0;
    out.push_back(g);
  }
}

int32_t seg_len(const Seg& g) {
  if (g.worm) return g.tiles * kTrackUnit;
  return is_straight(Piece(g.piece)) ? kTrackUnit : 46341;  // 65536 / sqrt(2)
}

static TileXY step_n(TileXY t, Edge e, int n) {
  switch (e) {
    case Edge::W: return {t.x - n, t.y};
    case Edge::E: return {t.x + n, t.y};
    case Edge::S: return {t.x, t.y - n};
    default: return {t.x, t.y + n};
  }
}

static Dir8 edge_dir(Edge e) {
  constexpr Dir8 t[4] = {Dir8::W, Dir8::E, Dir8::S, Dir8::N};
  return t[uint8_t(e)];
}

void seg_exit(const State& s, const Seg& g, TileXY& tile, Edge& edge) {
  (void)s;
  if (g.worm == 2) {
    tile = {g.x, g.y};
    edge = Edge(g.edge);
    return;
  }
  if (g.worm) {
    tile = step_n({g.x, g.y}, Edge(g.edge), g.tiles + 1);
    edge = opposite(Edge(g.edge));
    return;
  }
  tile = {g.x, g.y};
  edge = g.rev ? piece_from(Piece(g.piece)) : piece_to(Piece(g.piece));
}

Dir8 seg_heading(const State& s, const Seg& g) {
  (void)s;
  if (g.worm) return edge_dir(Edge(g.edge));
  return piece_heading(Piece(g.piece), g.rev != 0);
}

Seg seg_reversed(const State& s, const Seg& g) {
  (void)s;
  Seg r = g;
  if (g.worm == 2) {
    r.rev = g.rev ? 0 : 1;
    r.edge = uint8_t(opposite(Edge(g.edge)));
    return r;
  }
  if (g.worm) {
    const TileXY far_tile = step_n({g.x, g.y}, Edge(g.edge), g.tiles + 1);
    r.x = far_tile.x;
    r.y = far_tile.y;
    r.edge = uint8_t(opposite(Edge(g.edge)));
  } else {
    r.rev = g.rev ? 0 : 1;
  }
  return r;
}

void seg_heights(const State& s, const Seg& g, int& z0, int& z1) {
  if (g.worm) {
    const TileData& d = s.td({g.x, g.y});
    int z = 0;
    if (d.structure == Structure::BridgeHead) {
      if (const Bridge* b = s.find_bridge(d.structure_id)) z = b->deck;
    } else if (d.structure == Structure::TunnelMouth) {
      if (const Tunnel* tu = s.find_tunnel(d.structure_id)) z = tu->level;
    } else if (d.structure == Structure::Depot) {
      if (const Depot* dp = s.find_depot(d.structure_id)) z = s.eh({g.x, g.y}, dp->exit);
    }
    z0 = z1 = z;
    return;
  }
  int a, b;
  piece_heights(s, {g.x, g.y}, Piece(g.piece), a, b);
  z0 = g.rev ? b : a;
  z1 = g.rev ? a : b;
}

// The steps a train can take after g (in index order). Defined here so trains, placement and present share it.
void next_segs(const State& s, const Seg& g, std::vector<Seg>& out) {
  if (g.worm == 2) {
    if (!g.rev) return;  // going in: the end
    const TileXY t{g.x, g.y};
    if (!s.in_map(t)) return;
    const TileData& d = s.td(t);
    if (d.structure != Structure::Depot) return;
    const Depot* dp = s.find_depot(d.structure_id);
    if (!dp) return;
    const Piece p = axis_piece(edge_axis(dp->exit));
    Seg n;
    n.x = t.x;
    n.y = t.y;
    n.piece = uint8_t(p);
    n.rev = piece_to(p) == dp->exit ? 0 : 1;
    out.push_back(n);
    return;
  }
  if (g.worm) {
    const TileXY far_tile = step_n({g.x, g.y}, Edge(g.edge), g.tiles + 1);
    if (!s.in_map(far_tile)) return;
    const TileData& d = s.td(far_tile);
    if (d.structure == Structure::None) return;
    const Edge e = Edge(g.edge);
    Seg n;
    n.x = far_tile.x;
    n.y = far_tile.y;
    n.piece = uint8_t((e == Edge::W || e == Edge::E) ? Piece::WE : Piece::SN);
    n.rev = (e == Edge::W || e == Edge::S) ? 1 : 0;
    out.push_back(n);
    return;
  }
  const TileXY t{g.x, g.y};
  if (!s.in_map(t)) return;
  const Edge e = g.rev ? piece_from(Piece(g.piece)) : piece_to(Piece(g.piece));
  const TileData& d = s.td(t);
  if (d.structure == Structure::Depot && !edge_joins(s, t, e)) {
    // into the depot, behind its back wall
    Seg w;
    w.x = t.x;
    w.y = t.y;
    w.worm = 2;
    w.rev = 0;
    w.edge = uint8_t(e);
    w.tiles = kDepotInside;
    out.push_back(w);
    return;
  }
  if (d.structure != Structure::None && !edge_joins(s, t, e)) {
    // into the span or the hill
    Seg w;
    w.x = t.x;
    w.y = t.y;
    w.worm = 1;
    w.edge = uint8_t(e);
    if (d.structure == Structure::BridgeHead) {
      const Bridge* b = s.find_bridge(d.structure_id);
      if (!b) return;
      w.tiles = (b->axis == Axis::X ? b->b.x - b->a.x : b->b.y - b->a.y) - 1;
    } else {
      const Tunnel* tu = s.find_tunnel(d.structure_id);
      if (!tu) return;
      w.tiles = (tu->axis == Axis::X ? tu->b.x - tu->a.x : tu->b.y - tu->a.y) - 1;
    }
    out.push_back(w);
    return;
  }
  continuations(s, t, e, piece_heading(Piece(g.piece), g.rev != 0), out);
}

}  // namespace wb::detail
