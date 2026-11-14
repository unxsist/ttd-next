// The building commands of slice 1: track on the formation model, platforms, depots, and the
// map-making commands that go with them. Each has one planner, which lists what would be
// built, prices it and collects every problem; executing applies the planner's result.
#include <algorithm>
#include <string>
#include <vector>

#include "build_rules.h"
#include "sim_internal.h"

namespace wb {

namespace build_impl {

using namespace balance;

// The map as it will be once the items planned so far are built.
struct Overlay {
    const Map& map;
    std::vector<std::pair<u32, Tile>> changed;

    const Tile& get(u32 ti) const {
        for (const auto& c : changed)
            if (c.first == ti) return c.second;
        return map.tile_at(ti);
    }
    Tile& edit(u32 ti) {
        for (auto& c : changed)
            if (c.first == ti) return c.second;
        changed.emplace_back(ti, map.tile_at(ti));
        return changed.back().second;
    }
};

void problem(Plan& p, Err code, i32 x, i32 y, i32 item, i32 n1 = 0, i32 n2 = 0) {
    PlanProblem pr;
    pr.code = code;
    pr.x = x;
    pr.y = y;
    pr.item = item;
    pr.n1 = n1;
    pr.n2 = n2;
    p.problems.push_back(pr);
    if (item >= 0 && item < static_cast<i32>(p.items.size())) p.items[static_cast<std::size_t>(item)].bad = true;
}

bool any_reserved(const World& w, u32 ti, Layer layer) {
    for (int p = 0; p < kPieceCount; ++p)
        if (w.res.holder(make_ref(ti, layer, static_cast<Piece>(p), 0)) != kNoId) return true;
    return false;
}

// Turnout and diamond surcharges for adding `piece` to a tile that has `mask`.
i64 junction_price(u8 mask, Piece piece) {
    i64 price = 0;
    for (int q = 0; q < kPieceCount; ++q) {
        if ((mask & (1u << q)) == 0 || q == piece) continue;
        const bool share = kPieceEndA[q] == kPieceEndA[piece] || kPieceEndA[q] == kPieceEndB[piece] || kPieceEndB[q] == kPieceEndA[piece] ||
                           kPieceEndB[q] == kPieceEndB[piece];
        if (share) price += kPriceTurnout;
        else if (piece_is_straight(static_cast<Piece>(q)) && piece_is_straight(piece)) price += kPriceDiamond;
    }
    return price;
}

// One surface piece on a tile, with its formation. Adds the item to the plan; on success
// changes the overlay. Returns the item's index.
i32 plan_surface_piece(const World& w, Overlay& ov, Plan& plan, u8 company, i32 x, i32 y, Piece piece, u8 formation, i32 level, PlanWhat what, u8 rail = kRailPlain) {
    const Map& m = w.map;
    PlanItem it;
    it.what = what;
    it.x = x;
    it.y = y;
    it.layer = kLayerSurface;
    it.piece = piece;
    it.formation = formation;
    it.level = static_cast<i8>(level);
    const i32 index = static_cast<i32>(plan.items.size());
    plan.items.push_back(it);
    PlanItem& item = plan.items.back();
    if (x < 1 || y < 1 || x >= m.width() - 1 || y >= m.height() - 1) { // the outermost ring stays free
        problem(plan, Err::OutOfMap, x, y, index);
        return index;
    }
    if (form_kind(formation) < kFormFlat || form_kind(formation) > kFormTiltNW || (formation & ~(kFormKindMask | kFormHalf)) != 0 || level < 0 || level > kMaxHeight ||
        piece >= kPieceCount) {
        problem(plan, Err::BadArgument, x, y, index);
        return index;
    }
    const u32 ti = m.tile_index(x, y);
    const Tile& t = ov.get(ti);
    if ((t.track & piece_bit(piece)) != 0 && t.formation == formation && t.formation_level == level) {
        item.action = PlanAction::Keep; // dragging over your own track is harmless
        return index;
    }
    if ((t.flags & kTileBlocked) != 0) {
        problem(plan, Err::ObjectInTheWay, x, y, index);
        return index;
    }
    if (t.depot != 0 || (t.station != 0 && what == PlanWhat::Track)) {
        problem(plan, t.depot != 0 ? Err::TrackInTheWay : Err::StationInTheWay, x, y, index);
        return index;
    }
    if (t.formation != kFormNone && t.owner != company) {
        problem(plan, Err::NotOwner, x, y, index);
        return index;
    }
    i64 price = rules::piece_price(piece);
    if (t.formation != kFormNone) {
        if (t.formation != formation || t.formation_level != level) {
            problem(plan, Err::FormationDiffers, x, y, index, t.formation_level);
            return index;
        }
    } else {
        const rules::Fit fit = rules::fit_ground(m, x, y, formation, level);
        for (int k = 0; k < 4; ++k) item.d[k] = fit.d[k];
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return index;
        }
        price += fit.price;
        plan.cost_earth += fit.price;
        if (t.bridge != kAxisNone && t.bridge_level * kLevelMm - formation_top_mm(formation, level) < kUnderRail * kLevelMm) {
            problem(plan, Err::NoClearance, x, y, index, t.bridge_level - level);
            return index;
        }
        if (t.tunnel != kAxisNone && level - t.tunnel_level < kBoreHeadroom) {
            problem(plan, Err::NoCover, x, y, index, level - t.tunnel_level);
            return index;
        }
    }
    const u8 after = static_cast<u8>(t.track | piece_bit(piece));
    if (t.track != 0 && (rail_of(t, kLayerSurface) == kRailMaglev) != (rail == kRailMaglev)) { // a guideway is a network of its own
        problem(plan, Err::RailKindDiffers, x, y, index);
        return index;
    }
    if (rail == kRailMaglev && (t.road != 0 || t.station != 0)) {
        problem(plan, t.road != 0 ? Err::TrackInTheWay : Err::StationInTheWay, x, y, index);
        return index;
    }
    if (!road_track_compatible(t.road, after)) { // a road crosses here: only straight track at right angles
        problem(plan, Err::TrackInTheWay, x, y, index);
        return index;
    }
    if (!level_crossing_ok(m, x, y, t.road, after, formation, level)) { // ... on flat ground, at its level
        problem(plan, Err::NeedsFlatLand, x, y, index);
        return index;
    }
    // A one-metre climb carries one straight piece along it and nothing else; a tilt the
    // diagonals that run its way; a half level diagonals only.
    if (!rules::formation_carries(formation, after)) {
        problem(plan, Err::NeedsLevelTrack, x, y, index);
        return index;
    }
    if (any_reserved(w, ti, kLayerSurface)) {
        problem(plan, Err::TrainInTheWay, x, y, index);
        return index;
    }
    const i64 junction = junction_price(t.track, piece);
    const i64 guideway = rail == kRailMaglev ? rules::piece_price(piece) * (kPriceGuidewayFactor - 1) : 0;
    price += junction + guideway;
    plan.cost_track += rules::piece_price(piece) + junction + guideway;
    item.cost = static_cast<i32>(price);
    plan.cost += price;
    Tile& e = ov.edit(ti);
    if (t.track == 0) e.rail = with_rail(e.rail, kLayerSurface, rail); // new track on the tile: its kind (more track joins the tile's kind)
    e.track = after;
    e.formation = formation;
    e.formation_level = static_cast<i8>(level);
    e.owner = company;
    for (int p = 0; p < kPieceCount; ++p) // no signal stays on what has become a junction
        if (surface_piece_in_conflict(after, static_cast<Piece>(p))) e.signals = static_cast<u16>(e.signals & ~(3u << (2 * p)));
    return index;
}

void plan_deck_or_bore(const World& w, Overlay& ov, Plan& plan, u8 company, const TrackItem& in) {
    const Map& m = w.map;
    PlanItem it;
    it.x = in.x;
    it.y = in.y;
    it.layer = in.layer;
    it.piece = in.piece;
    it.level = in.level;
    it.bridge_kind = in.bridge_kind;
    const i32 index = static_cast<i32>(plan.items.size());
    plan.items.push_back(it);
    PlanItem& item = plan.items.back();
    const i32 x = in.x;
    const i32 y = in.y;
    if (x < 1 || y < 1 || x >= m.width() - 1 || y >= m.height() - 1) {
        problem(plan, Err::OutOfMap, x, y, index);
        return;
    }
    if (in.piece != kPieceNS && in.piece != kPieceEW) {
        problem(plan, Err::NeedsLevelTrack, x, y, index); // bridges and tunnels carry straight track only
        return;
    }
    const u8 axis = in.piece == kPieceNS ? kAxisNS : kAxisEW;
    const u32 ti = m.tile_index(x, y);
    const Tile& t = ov.get(ti);
    const bool deck = in.layer == kLayerBridge;
    const u8 have = deck ? t.bridge : t.tunnel;
    const i32 have_level = deck ? t.bridge_level : t.tunnel_level;
    if (have != kAxisNone) {
        if (have == axis && have_level == in.level) item.action = PlanAction::Keep;
        else problem(plan, Err::AlreadyBuilt, x, y, index, have_level);
        return;
    }
    if ((t.flags & kTileBlocked) != 0 && deck) {
        problem(plan, Err::ObjectInTheWay, x, y, index); // nothing is bridged over a building
        return;
    }
    i64 price = rules::piece_price(static_cast<Piece>(in.piece));
    plan.cost_track += price;
    if (deck) {
        const rules::Fit fit = rules::fit_deck(m, *w.content, x, y, in.level, in.bridge_kind);
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return;
        }
        if (t.formation != kFormNone) {
            const i32 top = (formation_top_mm(t.formation, t.formation_level) + kLevelMm - 1) / kLevelMm;
            if (in.level - top < kUnderRail) {
                problem(plan, Err::NoClearance, x, y, index, in.level - top, kUnderRail);
                return;
            }
        }
        price += fit.price;
        plan.cost_bridge += fit.price;
    } else {
        const rules::Fit fit = rules::fit_bore(m, x, y, in.level);
        if (fit.err != Err::Ok) {
            problem(plan, fit.err, x, y, index, fit.n1, fit.n2);
            return;
        }
        if (t.formation != kFormNone && t.formation_level - in.level < kBoreHeadroom) {
            problem(plan, Err::NoCover, x, y, index, t.formation_level - in.level);
            return;
        }
        // A mouth where the bore does not continue: one portal per open end.
        i64 structure = fit.price;
        const int dx = axis == kAxisEW ? 1 : 0;
        const int dy = axis == kAxisNS ? 1 : 0;
        for (const int s : {-1, 1}) {
            const Tile& n = ov.get(m.tile_index(x + dx * s, y + dy * s));
            if (n.tunnel == axis && n.tunnel_level == in.level) structure -= kTunnelPortal / 2; // it joins a bore that paid for a mouth here
            else structure += kTunnelPortal / 2;
        }
        price += max_of<i64>(structure, fit.price);
        plan.cost_tunnel += max_of<i64>(structure, fit.price);
    }
    item.cost = static_cast<i32>(price);
    plan.cost += price;
    Tile& e = ov.edit(ti);
    if (deck) {
        e.bridge = axis;
        e.bridge_level = in.level;
        e.bridge_kind = in.bridge_kind;
    } else {
        e.tunnel = axis;
        e.tunnel_level = in.level;
    }
    e.rail = with_rail(e.rail, in.layer, static_cast<u8>(in.rail & 3));
    if (e.formation == kFormNone) e.owner = company;
}

// Track must run straight on from each end of a bridge for the length of its abutment.
void check_abutments(const World& w, const Overlay& ov, Plan& plan) {
    const Map& m = w.map;
    for (const auto& ch : ov.changed) {
        const i32 x = m.tile_x(ch.first);
        const i32 y = m.tile_y(ch.first);
        // Every bridge end within two tiles of a changed tile, along either axis.
        for (const u8 axis : {static_cast<u8>(kAxisNS), static_cast<u8>(kAxisEW)}) {
            const int dx = axis == kAxisEW ? 1 : 0;
            const int dy = axis == kAxisNS ? 1 : 0;
            for (int k = -3; k <= 3; ++k) {
                const i32 bx = x + dx * k;
                const i32 by = y + dy * k;
                if (!m.has_tile(bx, by)) continue;
                const Tile& b = ov.get(m.tile_index(bx, by));
                if (b.bridge != axis) continue;
                const i32 reach = rules::abutment_tiles(*w.content, b.bridge_kind);
                for (const int s : {-1, 1}) {
                    if (!m.has_tile(bx + dx * s, by + dy * s)) continue;
                    const Tile& first = ov.get(m.tile_index(bx + dx * s, by + dy * s));
                    if (first.bridge == axis && first.bridge_level == b.bridge_level) continue; // not an end
                    for (i32 n = 1; n <= reach; ++n) {
                        const i32 ax = bx + dx * s * n;
                        const i32 ay = by + dy * s * n;
                        if (!m.has_tile(ax, ay)) break;
                        const Tile& a = ov.get(m.tile_index(ax, ay));
                        if (a.track == 0) break; // nothing joins the bridge here (yet)
                        if (a.track != piece_bit(axis_piece(axis))) {
                            bool known = false;
                            for (const PlanProblem& pr : plan.problems) known = known || (pr.code == Err::BridgeNeedsStraight && pr.x == ax && pr.y == ay);
                            if (!known) {
                                i32 item = -1;
                                for (std::size_t i = 0; i < plan.items.size(); ++i)
                                    if (plan.items[i].x == ax && plan.items[i].y == ay && plan.items[i].layer == kLayerSurface) item = static_cast<i32>(i);
                                problem(plan, Err::BridgeNeedsStraight, ax, ay, item, reach);
                            }
                        }
                    }
                }
            }
        }
    }
}

// Height in millimetres of the layer's piece of tile `t` that ends at edge e, or kNoEnd when none does.
constexpr i32 kNoEnd = -1000000;
i32 end_level(const Tile& t, int layer, Edge e) {
    if (layer == kLayerSurface) {
        for (int p = 0; p < kPieceCount; ++p)
            if ((t.track & (1u << p)) != 0 && (kPieceEndA[p] == e || kPieceEndB[p] == e)) return formation_edge_mm(t.formation, t.formation_level, e);
        return kNoEnd;
    }
    const u8 axis = layer == kLayerBridge ? t.bridge : t.tunnel;
    if (axis == kAxisNone) return kNoEnd;
    const Piece p = axis_piece(axis);
    if (kPieceEndA[p] != e && kPieceEndB[p] != e) return kNoEnd;
    return (layer == kLayerBridge ? t.bridge_level : t.tunnel_level) * kLevelMm;
}

// Rails that meet must meet at one level. Two pieces that end at the same point from either
// side are either joined (the same level) or one passes well clear of the other; anything
// in between is a step in the track.
void check_joints(const World& w, const Overlay& ov, Plan& plan) {
    const Map& m = w.map;
    for (const auto& ch : ov.changed) {
        const i32 x = m.tile_x(ch.first);
        const i32 y = m.tile_y(ch.first);
        for (int e = 0; e < 4; ++e) {
            const i32 nx = x + kEdgeDx[e];
            const i32 ny = y + kEdgeDy[e];
            if (!m.has_tile(nx, ny)) continue;
            const Tile& n = ov.get(m.tile_index(nx, ny));
            for (int la = 0; la < 3; ++la) {
                const i32 mine = end_level(ch.second, la, static_cast<Edge>(e));
                if (mine == kNoEnd) continue;
                bool joined = false;
                i32 step = 0;
                i32 other = 0;
                for (int lb = 0; lb < 3; ++lb) {
                    const i32 theirs = end_level(n, lb, opposite_edge(static_cast<Edge>(e)));
                    if (theirs == kNoEnd) continue;
                    if (theirs == mine) joined = true;
                    else if (abs_of(theirs - mine) < kUnderRail * kLevelMm && (step == 0 || abs_of(theirs - mine) < abs_of(step))) {
                        step = theirs - mine;
                        other = theirs;
                    }
                }
                if (joined || step == 0) continue;
                bool known = false;
                for (const PlanProblem& pr : plan.problems)
                    known = known || (pr.code == Err::FormationDiffers && ((pr.x == x && pr.y == y) || (pr.x == nx && pr.y == ny)));
                if (known) continue;
                i32 item = -1;
                for (std::size_t i = 0; i < plan.items.size(); ++i)
                    if (plan.items[i].x == x && plan.items[i].y == y && plan.items[i].layer == la) item = static_cast<i32>(i);
                problem(plan, Err::FormationDiffers, x, y, item, other / kLevelMm, mine / kLevelMm);
            }
        }
    }
}

// Base prices times the tier's factor, item by item and in each column.
void scale_plan(const World& w, Plan& plan) {
    const TierRules* t = w.tier_rules();
    if (t == nullptr || t->build_permille == 1000) return;
    const i32 f = t->build_permille;
    for (PlanItem& it : plan.items) it.cost = static_cast<i32>(scale_permille(it.cost, f));
    plan.cost_track = scale_permille(plan.cost_track, f);
    plan.cost_earth = scale_permille(plan.cost_earth, f);
    plan.cost_bridge = scale_permille(plan.cost_bridge, f);
    plan.cost_tunnel = scale_permille(plan.cost_tunnel, f);
    plan.cost_vehicles = scale_permille(plan.cost_vehicles, f);
    plan.cost = plan.cost_track + plan.cost_earth + plan.cost_bridge + plan.cost_tunnel + plan.cost_vehicles;
}

void finish_money(const World& w, const Command& c, Plan& plan) {
    if (c.type != CmdType::Undo) scale_plan(w, plan); // an undo gives back what was paid
    const Company& co = w.companies[c.company];
    plan.available = co.unlimited ? (static_cast<i64>(1) << 60) : co.money;
    if (co.unlimited) return;
    if (plan.cost > co.money) problem(plan, Err::NotEnoughMoney, -1, -1, -1, static_cast<i32>(min_of<i64>(plan.cost, 0x7FFFFFFF)), static_cast<i32>(clamp_of<i64>(co.money, 0, 0x7FFFFFFF)));
}

// ---- LayTrack ----------------------------------------------------------------

void plan_lay_track(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    std::vector<TrackItem> items;
    track_items_of(c, items);
    if (items.empty() || items.size() > 4096) {
        if (items.size() > 4096) problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    plan.items.reserve(items.size());
    for (const TrackItem& in : items) {
        if ((in.rail & 3) == kRailMaglev) {
            const i32 from = w.content->available_from("track_maglev");
            if (from > 0 && w.cal.year < from) {
                problem(plan, Err::NotOnSale, in.x, in.y, -1, from);
                continue;
            }
        }
        if (in.layer == kLayerSurface) plan_surface_piece(w, ov, plan, c.company, in.x, in.y, static_cast<Piece>(in.piece), in.formation, in.level, PlanWhat::Track, static_cast<u8>(in.rail & 3));
        else if (in.layer == kLayerBridge || in.layer == kLayerTunnel) plan_deck_or_bore(w, ov, plan, c.company, in);
        else problem(plan, Err::BadArgument, in.x, in.y, -1);
    }
    check_abutments(w, ov, plan);
    check_joints(w, ov, plan);
}

// ---- LiftTrack ---------------------------------------------------------------

void plan_lift_track(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<TrackItem> items;
    track_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const TrackItem& in : items) {
        if (!m.has_tile(in.x, in.y) || in.piece >= kPieceCount || in.layer > kLayerTunnel) continue;
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const Piece piece = static_cast<Piece>(in.piece);
        const PieceRef ref = make_ref(ti, static_cast<Layer>(in.layer), piece, 0);
        bool there = false;
        if (in.layer == kLayerSurface) there = (t.track & piece_bit(piece)) != 0;
        else if (in.layer == kLayerBridge) there = t.bridge != kAxisNone && axis_piece(t.bridge) == piece;
        else there = t.tunnel != kAxisNone && axis_piece(t.tunnel) == piece;
        if (!there) continue; // nothing to lift here
        PlanItem it;
        it.action = PlanAction::Remove;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.piece = in.piece;
        it.formation = t.formation;
        it.level = in.layer == kLayerSurface ? t.formation_level : (in.layer == kLayerBridge ? t.bridge_level : t.tunnel_level);
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        if (in.layer == kLayerSurface && (t.station != 0 || t.depot != 0)) {
            problem(plan, Err::StationInTheWay, in.x, in.y, index); // remove the platform or the depot first
            continue;
        }
        if (w.res.holder(ref) != kNoId) {
            problem(plan, Err::TrainInTheWay, in.x, in.y, index);
            continue;
        }
        const i64 salvage = rules::piece_price(piece) * kSalvagePercent / 100;
        plan.items.back().cost = static_cast<i32>(-salvage);
        plan.cost -= salvage;
        plan.cost_track -= salvage;
        Tile& e = ov.edit(ti);
        e.signals = static_cast<u16>(e.signals & ~(3u << (2 * signal_slot(static_cast<Layer>(in.layer), piece))));
        if (in.layer == kLayerSurface) {
            e.track = static_cast<u8>(e.track & ~piece_bit(piece));
            if (e.track == 0) {
                e.formation = kFormNone;
                e.formation_level = 0;
            }
        } else if (in.layer == kLayerBridge) {
            e.bridge = kAxisNone;
            e.bridge_kind = 0;
        } else {
            e.tunnel = kAxisNone;
        }
        if (e.track == 0 && e.bridge == kAxisNone && e.tunnel == kAxisNone) e.owner = 0xFF;
    }
}

// ---- Signals -----------------------------------------------------------------

// ---- Track kinds --------------------------------------------------------------

i64 rail_price(u8 kind) { return kind == kRailElectric ? kPriceWires : (kind == kRailHighSpeed ? kPriceHighSpeed : 0); }

void plan_rail(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<RailItem> items;
    rail_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const RailItem& in : items) {
        PlanItem it;
        it.what = PlanWhat::Rail;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.rail = in.kind;
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (!m.has_tile(in.x, in.y) || in.layer > kLayerTunnel) {
            problem(plan, Err::OutOfMap, in.x, in.y, index);
            continue;
        }
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const bool has = in.layer == kLayerSurface ? t.track != 0 : (in.layer == kLayerBridge ? t.bridge != kAxisNone : t.tunnel != kAxisNone);
        if (!has) {
            problem(plan, Err::NothingThere, in.x, in.y, index);
            continue;
        }
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        const u8 from = rail_of(t, in.layer);
        if (from == in.kind) {
            plan.items.back().action = PlanAction::Keep;
            continue;
        }
        const char* what = in.kind == kRailElectric ? "track_electric" : (in.kind == kRailHighSpeed ? "track_highspeed" : (in.kind == kRailMaglev ? "track_maglev" : ""));
        const i32 year = what[0] != 0 ? w.content->available_from(what) : 0;
        if (in.kind > from && year > 0 && w.cal.year < year) {
            problem(plan, Err::NotOnSale, in.x, in.y, index, year);
            continue;
        }
        if (in.kind == kRailMaglev || from == kRailMaglev) {
            // A guideway is a network of its own: not under a train, and the whole tile at once.
            if (any_reserved(w, ti, static_cast<Layer>(in.layer))) {
                problem(plan, Err::TrainInTheWay, in.x, in.y, index);
                continue;
            }
            if (in.layer == kLayerSurface && (t.road != 0 || t.station != 0 || t.depot != 0)) {
                problem(plan, Err::StationInTheWay, in.x, in.y, index);
                continue;
            }
        }
        // Upgrading pays the difference; taking back gives a fifth of it.
        i64 cost = 0;
        int pieces = 1;
        if (in.layer == kLayerSurface) {
            pieces = 0;
            for (int p = 0; p < kPieceCount; ++p) pieces += (t.track & (1u << p)) != 0 ? 1 : 0;
        }
        if (in.kind == kRailMaglev) cost = kPriceStraight * (kPriceGuidewayFactor - 1) * pieces;
        else if (from == kRailMaglev) cost = -kPriceStraight * (kPriceGuidewayFactor - 1) * pieces * kSalvagePercent / 100 + rail_price(in.kind);
        else if (rail_price(in.kind) >= rail_price(from)) cost = rail_price(in.kind) - rail_price(from);
        else cost = -(rail_price(from) - rail_price(in.kind)) * kSalvagePercent / 100;
        plan.items.back().cost = static_cast<i32>(cost);
        plan.items.back().action = PlanAction::Build;
        plan.cost += cost;
        plan.cost_track += cost;
        Tile& e = ov.edit(ti);
        e.rail = with_rail(e.rail, in.layer, in.kind);
    }
}

void plan_signals(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    std::vector<SignalItem> items;
    signal_items_of(c, items);
    if (items.size() > 4096) {
        problem(plan, Err::TooMany, -1, -1, -1);
        return;
    }
    for (const SignalItem& in : items) {
        PlanItem it;
        it.what = PlanWhat::Signal;
        it.x = in.x;
        it.y = in.y;
        it.layer = in.layer;
        it.piece = in.piece;
        it.signal = in.directions;
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        if (!m.has_tile(in.x, in.y) || in.piece >= kPieceCount || in.layer > kLayerTunnel) {
            problem(plan, m.has_tile(in.x, in.y) ? Err::BadArgument : Err::OutOfMap, in.x, in.y, index);
            continue;
        }
        const u32 ti = m.tile_index(in.x, in.y);
        const Tile& t = ov.get(ti);
        const Layer layer = static_cast<Layer>(in.layer);
        const Piece piece = static_cast<Piece>(in.piece);
        const PieceRef ref = make_ref(ti, layer, piece, 0);
        plan.items.back().level = layer == kLayerSurface ? t.formation_level : (layer == kLayerBridge ? t.bridge_level : t.tunnel_level);
        if (!piece_present(m, ref)) {
            problem(plan, Err::NothingThere, in.x, in.y, index);
            continue;
        }
        if (t.owner != c.company) {
            problem(plan, Err::NotOwner, in.x, in.y, index);
            continue;
        }
        const int slot = signal_slot(layer, piece);
        const u8 have = static_cast<u8>((t.signals >> (2 * slot)) & 3u);
        const u8 want = static_cast<u8>(in.directions & 3u);
        if (have == want) {
            plan.items.back().action = PlanAction::Keep;
            continue;
        }
        if (want != 0 && layer == kLayerSurface && surface_piece_in_conflict(t.track, piece)) {
            problem(plan, Err::SignalOnJunction, in.x, in.y, index);
            continue;
        }
        // A piece signalled one way cannot be run the other way: not under a train that is doing so.
        if (want == 1 || want == 2) {
            const u32 holder = w.res.holder(ref);
            const int dir = holder != kNoId ? train_claim_direction(w, holder, ref) : -1;
            if (dir >= 0 && dir != (want == 1 ? 0 : 1)) {
                problem(plan, Err::TrainInTheWay, in.x, in.y, index);
                continue;
            }
        }
        i64 cost = 0;
        for (int d = 0; d < 2; ++d) {
            const bool was = (have & (1u << d)) != 0;
            const bool will = (want & (1u << d)) != 0;
            if (will && !was) cost += kPriceSignal;
            if (was && !will) cost -= kPriceSignal * kSalvagePercent / 100;
        }
        plan.items.back().action = want == 0 ? PlanAction::Remove : PlanAction::Build;
        plan.items.back().cost = static_cast<i32>(cost);
        plan.cost += cost;
        plan.cost_track += cost;
        Tile& e = ov.edit(ti);
        e.signals = static_cast<u16>((e.signals & ~(3u << (2 * slot))) | (static_cast<u32>(want) << (2 * slot)));
    }
}

// ---- Platforms ---------------------------------------------------------------

struct Reach {
    i64 houses = 0;
    i64 people = 0;
    i64 accept_passengers = 0;
    i64 accept_mail = 0;
};

// What a set of station tiles reaches: every house within kReachTiles of one of them.
Reach reach_of(const World& w, const std::vector<u32>& tiles) {
    Reach r;
    const Map& m = w.map;
    for (u32 ti = 0; ti < w.towns.slot_count(); ++ti) {
        if (!w.towns.alive_at(ti)) continue;
        for (const House& h : w.towns.at(ti).houses) {
            const i32 hx = m.tile_x(h.tile);
            const i32 hy = m.tile_y(h.tile);
            bool in = false;
            for (const u32 st : tiles) {
                if (max_of(abs_of(m.tile_x(st) - hx), abs_of(m.tile_y(st) - hy)) <= kReachTiles) {
                    in = true;
                    break;
                }
            }
            if (!in) continue;
            const MapObject* o = m.objects.get(h.object);
            if (o == nullptr) continue;
            const ObjectType& type = w.content->objects[o->type];
            ++r.houses;
            r.people += h.population;
            r.accept_passengers += type.accept_passengers;
            r.accept_mail += type.accept_mail;
        }
    }
    return r;
}

struct PlatformPlan {
    u32 station = kNoId; // the station joined, or kNoId for a new one
    std::vector<u32> tiles;
};

void plan_platform(const World& w, const Command& c, Plan& plan, Overlay& ov, PlatformPlan& pp) {
    const Map& m = w.map;
    const i32 x0 = c.a[0];
    const i32 y0 = c.a[1];
    const i32 axis = c.a[2];
    const i32 length = c.a[3];
    const i32 level = c.a[4];
    pp.station = static_cast<u32>(c.a[5]);
    if ((axis != kAxisNS && axis != kAxisEW) || length < 1 || length > 64) {
        problem(plan, Err::BadArgument, x0, y0, -1);
        return;
    }
    if (pp.station != kNoId) {
        const Station* st = w.stations.get(pp.station);
        if (st == nullptr || st->owner != c.company) {
            problem(plan, st == nullptr ? Err::NoSuchEntity : Err::NotOwner, x0, y0, -1);
            return;
        }
    } else if (w.stations.slot_count() >= 65534) {
        problem(plan, Err::TooMany, x0, y0, -1);
        return;
    }
    const int dx = axis == kAxisEW ? 1 : 0;
    const int dy = axis == kAxisNS ? 1 : 0;
    const Piece piece = axis_piece(static_cast<u8>(axis));
    for (i32 i = 0; i < length; ++i) {
        const i32 x = x0 + dx * i;
        const i32 y = y0 + dy * i;
        if (!m.has_tile(x, y)) {
            problem(plan, Err::OutOfMap, x, y, -1);
            continue;
        }
        const u32 ti = m.tile_index(x, y);
        const Tile before = ov.get(ti);
        if (before.station != 0) {
            problem(plan, Err::StationInTheWay, x, y, -1);
            continue;
        }
        if (before.track != 0 && before.track != piece_bit(piece)) {
            problem(plan, Err::TrackInTheWay, x, y, -1); // a platform stands along plain straight track
            continue;
        }
        if (before.formation != kFormNone && before.formation != kFormFlat) {
            problem(plan, Err::NeedsLevelTrack, x, y, -1);
            continue;
        }
        const i32 at = before.formation != kFormNone ? before.formation_level : level;
        const u8 kind = before.track != 0 ? rail_of(before, kLayerSurface) : static_cast<u8>(kRailPlain);
        const i32 track_item = plan_surface_piece(w, ov, plan, c.company, x, y, piece, kFormFlat, at, PlanWhat::Platform, kind);
        if (plan.items[static_cast<std::size_t>(track_item)].bad) continue;
        plan.items[static_cast<std::size_t>(track_item)].action = PlanAction::Build;
        plan.items[static_cast<std::size_t>(track_item)].cost += static_cast<i32>(kPricePlatformTile);
        plan.cost += kPricePlatformTile;
        plan.cost_track += kPricePlatformTile;
        ov.edit(ti).station = 0xFFFF; // marked; the real tag is set when executed
        pp.tiles.push_back(ti);
        // A run that touches a station of the company joins it.
        if (pp.station == kNoId) {
            for (int e = 0; e < 4; ++e) {
                const i32 nx = x + kEdgeDx[e];
                const i32 ny = y + kEdgeDy[e];
                if (!m.has_tile(nx, ny)) continue;
                const Tile& n = m.tile(nx, ny);
                if (n.station != 0 && n.owner == c.company && w.stations.alive_at(n.station - 1u)) {
                    pp.station = w.stations.id_at(n.station - 1u);
                    break;
                }
            }
        }
    }
    std::vector<u32> all = pp.tiles;
    if (pp.station != kNoId) {
        const Station* st = w.stations.get(pp.station);
        if (st != nullptr) all.insert(all.end(), st->tiles.begin(), st->tiles.end());
    }
    check_joints(w, ov, plan);
    const Reach r = reach_of(w, all);
    plan.info[0] = r.houses;
    plan.info[1] = r.people;
    plan.info[2] = r.accept_passengers;
    plan.info[3] = r.accept_mail;
    plan.id = pp.station;
}

// ---- Depots ------------------------------------------------------------------

void plan_depot(const World& w, const Command& c, Plan& plan, Overlay& ov) {
    const Map& m = w.map;
    const i32 x = c.a[0];
    const i32 y = c.a[1];
    const i32 entry = c.a[2];
    if (entry < 0 || entry > 3 || !m.has_tile(x, y)) {
        problem(plan, m.has_tile(x, y) ? Err::BadArgument : Err::OutOfMap, x, y, -1);
        return;
    }
    const Tile& t = m.tile(x, y);
    if (t.track != 0 || t.station != 0 || t.depot != 0) {
        problem(plan, Err::TrackInTheWay, x, y, -1);
        return;
    }
    if (w.depots.slot_count() >= 65534) {
        problem(plan, Err::TooMany, x, y, -1);
        return;
    }
    const Piece piece = (entry == kEdgeN || entry == kEdgeS) ? kPieceNS : kPieceEW;
    const i32 item = plan_surface_piece(w, ov, plan, c.company, x, y, piece, kFormFlat, c.a[3], PlanWhat::Depot, static_cast<u8>(c.a[4] & 3));
    if (plan.items[static_cast<std::size_t>(item)].bad) return;
    plan.items[static_cast<std::size_t>(item)].cost += static_cast<i32>(kPriceDepot);
    plan.cost += kPriceDepot;
    plan.cost_track += kPriceDepot;
    check_joints(w, ov, plan);
}

// ---- Applying ----------------------------------------------------------------

void book_construction(World& w, u8 company, i64 cost) {
    Company& co = w.companies[company];
    if (co.unlimited) return;
    co.money -= cost;
    co.month.construction += cost;
    co.total.construction += cost;
}

// Trees, bushes and other loose things do not stay on a tile that is built on.
void clear_loose_objects(World& w, std::vector<u32> tiles, UndoRecord* rec) {
    if (tiles.empty()) return;
    std::sort(tiles.begin(), tiles.end());
    Map& m = w.map;
    for (const u32 ti : tiles) {
        m.tile_at(ti).forest_type = 0;
        m.tile_at(ti).forest_density = 0;
    }
    for (u32 i = 0; i < m.objects.slot_count(); ++i) {
        if (!m.objects.alive_at(i)) continue;
        const MapObject& o = m.objects.at(i);
        const ObjectType& type = w.content->objects[o.type];
        if ((type.flags & (kObjBlocks | kObjOnWater)) != 0) continue;
        const i32 tx = min_of(o.x_mm / kTileMm, m.width() - 1);
        const i32 ty = min_of(o.y_mm / kTileMm, m.height() - 1);
        if (!std::binary_search(tiles.begin(), tiles.end(), m.tile_index(tx, ty))) continue;
        if (rec != nullptr) {
            UndoObject gone;
            gone.id = m.objects.id_at(i);
            gone.object = o;
            rec->objects.push_back(gone);
        }
        m.objects.destroy(m.objects.id_at(i));
    }
}

// Applies what was planned. `rec`, when given, receives what it takes to take it back.
void apply_overlay(World& w, const Overlay& ov, bool clear, UndoRecord* rec = nullptr) {
    std::vector<u32> built;
    for (const auto& ch : ov.changed) {
        Tile& t = w.map.tile_at(ch.first);
        if (clear && ch.second.track != 0 && t.track == 0) built.push_back(ch.first);
        if (rec != nullptr) {
            UndoTile ut;
            ut.index = ch.first;
            ut.before = t;
            rec->tiles.push_back(ut);
        }
        t = ch.second;
    }
    if (clear) clear_loose_objects(w, built, rec);
    if (rec != nullptr)
        for (UndoTile& ut : rec->tiles) ut.after = w.map.tile_at(ut.index);
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    trains_on_track_change(w);
    world_event(w, EventType::TrackChanged, 0, 0);
}

std::string numbered(const char* base, u32 n) {
    std::string s = base;
    std::string digits;
    do {
        digits.insert(digits.begin(), static_cast<char>('0' + n % 10));
        n /= 10;
    } while (n != 0);
    return s + digits;
}

u32 nearest_town(const World& w, i32 x, i32 y, i32 within) {
    u32 best = kNoId;
    i32 best_d = within + 1;
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        const Town& t = w.towns.at(i);
        const i32 d = max_of(abs_of(t.cx - x), abs_of(t.cy - y));
        if (d < best_d) {
            best_d = d;
            best = w.towns.id_at(i);
        }
    }
    return best;
}

// ---- Undo ---------------------------------------------------------------------

void keep_undo(World& w, UndoRecord& rec, const Command& c, i64 money) {
    rec.seq = ++w.undo_seq;
    rec.company = c.company;
    rec.type = static_cast<u8>(c.type);
    rec.tick = w.tick;
    rec.money = w.companies[c.company].unlimited ? 0 : money;
    w.undo.push_back(std::move(rec));
    u32 kept = 0;
    for (const UndoRecord& r : w.undo) kept += r.company == c.company ? 1u : 0u;
    for (std::size_t i = 0; kept > kUndoKeep && i < w.undo.size(); ++i) {
        if (w.undo[i].company != c.company) continue;
        w.undo.erase(w.undo.begin() + static_cast<std::ptrdiff_t>(i));
        --kept;
        --i;
    }
}

i32 find_undo(const World& w, u8 company, i32 seq) {
    for (std::size_t i = w.undo.size(); i-- > 0;)
        if (w.undo[i].company == company && (seq < 0 || w.undo[i].seq == static_cast<u32>(seq))) return static_cast<i32>(i);
    return -1;
}

void plan_undo(const World& w, const Command& c, Plan& plan, i32& which) {
    const Map& m = w.map;
    which = find_undo(w, c.company, c.a[0]);
    if (which < 0) {
        problem(plan, Err::NothingToUndo, -1, -1, -1);
        return;
    }
    const UndoRecord& rec = w.undo[static_cast<std::size_t>(which)];
    plan.id = rec.seq;
    for (const UndoTile& ut : rec.tiles) {
        const i32 x = m.tile_x(ut.index);
        const i32 y = m.tile_y(ut.index);
        const Tile& now = m.tile_at(ut.index);
        if (!tile_equal(now, ut.after)) {
            problem(plan, Err::UndoChanged, x, y, -1);
            continue;
        }
        // What goes and what comes back, for the ghost.
        const auto item = [&](PlanAction action, int layer, Piece piece, const Tile& from) {
            PlanItem it;
            it.action = action;
            it.x = x;
            it.y = y;
            it.layer = static_cast<u8>(layer);
            it.piece = piece;
            it.formation = layer == kLayerSurface ? from.formation : static_cast<u8>(kFormFlat);
            it.level = layer == kLayerSurface ? from.formation_level : (layer == kLayerBridge ? from.bridge_level : from.tunnel_level);
            it.bridge_kind = from.bridge_kind;
            plan.items.push_back(it);
        };
        bool rails_change = false;
        for (int p = 0; p < kPieceCount; ++p) {
            const bool was = (ut.before.track & (1u << p)) != 0;
            const bool is = (ut.after.track & (1u << p)) != 0;
            if (is && !was) item(PlanAction::Remove, kLayerSurface, static_cast<Piece>(p), ut.after);
            if (was && !is) item(PlanAction::Build, kLayerSurface, static_cast<Piece>(p), ut.before);
            rails_change = rails_change || was != is;
        }
        if (ut.after.bridge != ut.before.bridge || ut.after.bridge_level != ut.before.bridge_level) {
            if (ut.after.bridge != kAxisNone) item(PlanAction::Remove, kLayerBridge, axis_piece(ut.after.bridge), ut.after);
            if (ut.before.bridge != kAxisNone) item(PlanAction::Build, kLayerBridge, axis_piece(ut.before.bridge), ut.before);
            rails_change = true;
        }
        if (ut.after.tunnel != ut.before.tunnel || ut.after.tunnel_level != ut.before.tunnel_level) {
            if (ut.after.tunnel != kAxisNone) item(PlanAction::Remove, kLayerTunnel, axis_piece(ut.after.tunnel), ut.after);
            if (ut.before.tunnel != kAxisNone) item(PlanAction::Build, kLayerTunnel, axis_piece(ut.before.tunnel), ut.before);
            rails_change = true;
        }
        // Not under a train: no piece of a tile whose rails, platform or signals change may be held.
        if (rails_change || ut.after.station != ut.before.station || ut.after.signals != ut.before.signals || ut.after.depot != ut.before.depot) {
            if (any_reserved(w, ut.index, kLayerSurface) || any_reserved(w, ut.index, kLayerBridge) || any_reserved(w, ut.index, kLayerTunnel))
                problem(plan, Err::TrainInTheWay, x, y, -1);
        }
    }
    for (const UndoCorner& uc : rec.corners) {
        if (m.corner(uc.x, uc.y) != uc.after) {
            problem(plan, Err::UndoChanged, uc.x, uc.y, -1);
            continue;
        }
        PlanItem it;
        it.what = PlanWhat::Land;
        it.x = uc.x;
        it.y = uc.y;
        it.level = uc.before;
        it.d[0] = static_cast<i8>(uc.before - uc.after);
        plan.items.push_back(it);
    }
    if (rec.station != kNoId) { // the station it made goes with it: not while a line calls there
        for (u32 i = 0; i < w.lines.slot_count(); ++i) {
            if (!w.lines.alive_at(i)) continue;
            for (const LineStop& stop : w.lines.at(i).stops) {
                if (stop.station != rec.station) continue;
                const Station* st = w.stations.get(rec.station);
                const u32 at = st != nullptr ? st->ref_tile : 0;
                problem(plan, Err::LineCallsHere, m.tile_x(at), m.tile_y(at), -1);
                i = w.lines.slot_count();
                break;
            }
        }
    }
    if (rec.depot != kNoId) {
        for (u32 i = 0; i < w.trains.slot_count(); ++i) {
            if (!w.trains.alive_at(i) || w.trains.at(i).depot != rec.depot) continue;
            const Train& t = w.trains.at(i);
            if (t.state != TrainState::InDepot && !t.emerging) continue;
            const Depot* d = w.depots.get(rec.depot);
            problem(plan, Err::TrainInTheWay, d != nullptr ? m.tile_x(d->tile) : -1, d != nullptr ? m.tile_y(d->tile) : -1, -1);
            break;
        }
    }
    plan.cost = -rec.money; // it all comes back (and salvage that was paid out is paid back)
    plan.cost_track = plan.cost;
}

void apply_undo(World& w, i32 which) {
    UndoRecord rec = std::move(w.undo[static_cast<std::size_t>(which)]);
    w.undo.erase(w.undo.begin() + which);
    if (rec.seq == w.undo_seq) --w.undo_seq;
    Map& m = w.map;
    std::vector<u32> stations_touched;
    for (const UndoTile& ut : rec.tiles) {
        if (ut.after.station != 0 && ut.before.station != ut.after.station) {
            const u32 slot = ut.after.station - 1u;
            if (w.stations.alive_at(slot)) {
                Station& st = w.stations.at(slot);
                for (std::size_t k = 0; k < st.tiles.size(); ++k) {
                    if (st.tiles[k] != ut.index) continue;
                    st.tiles.erase(st.tiles.begin() + static_cast<std::ptrdiff_t>(k));
                    break;
                }
                bool seen = false;
                for (const u32 s : stations_touched) seen = seen || s == slot;
                if (!seen) stations_touched.push_back(slot);
            }
        }
        m.tile_at(ut.index) = ut.before;
    }
    for (const UndoCorner& uc : rec.corners) m.set_corner(uc.x, uc.y, uc.before);
    for (std::size_t k = rec.objects.size(); k-- > 0;) // back under the ids they had, when those are still free
        if (!m.objects.restore(rec.objects[k].id, rec.objects[k].object)) m.objects.create(rec.objects[k].object);
    if (rec.station != kNoId) w.stations.retract(rec.station);
    if (rec.depot != kNoId) w.depots.retract(rec.depot);
    for (const u32 slot : stations_touched) {
        if (!w.stations.alive_at(slot)) continue;
        Station& st = w.stations.at(slot);
        if (st.tiles.empty()) w.stations.destroy(w.stations.id_at(slot));
        else station_update_acceptance(w, slot);
    }
    Company& co = w.companies[rec.company];
    if (!co.unlimited) {
        co.money += rec.money;
        co.month.construction -= rec.money;
        co.total.construction -= rec.money;
    }
    w.graph_dirty = true;
    ++w.track_revision;
    ++w.land_revision;
    ++w.meta_revision;
    trains_on_track_change(w);
    world_event(w, EventType::TrackChanged, 0, 0);
    world_event(w, EventType::LandChanged, 0, 0);
}

// ---- Land -------------------------------------------------------------------

// Raise or lower corners by a metre. Neighbours follow as far as the steepest slope allows.
// Land under track may move as long as the track's bank or cutting stays within its reach.
void plan_shape_land(const World& w, const Command& c, Plan& plan, std::vector<UndoCorner>& moves) {
    const Map& m = w.map;
    const i32 cx = c.a[0];
    const i32 cy = c.a[1];
    const i32 delta = c.a[2];
    const i32 size = c.a[3];
    if ((delta != 1 && delta != -1) || size < 0 || size > 16) {
        problem(plan, Err::BadArgument, cx, cy, -1);
        return;
    }
    if (!m.has_corner(cx, cy) || !m.has_corner(cx + size, cy + size)) {
        problem(plan, Err::OutOfMap, cx, cy, -1);
        return;
    }
    const auto find = [&](i32 x, i32 y) {
        for (std::size_t k = 0; k < moves.size(); ++k)
            if (moves[k].x == x && moves[k].y == y) return static_cast<i32>(k);
        return -1;
    };
    const auto height_of = [&](i32 x, i32 y) {
        const i32 k = find(x, y);
        return k >= 0 ? static_cast<i32>(moves[static_cast<std::size_t>(k)].after) : m.corner(x, y);
    };
    const auto move_to = [&](i32 x, i32 y, i32 h) {
        const i32 k = find(x, y);
        if (k >= 0) {
            UndoCorner& uc = moves[static_cast<std::size_t>(k)];
            if ((delta > 0 && h > uc.after) || (delta < 0 && h < uc.after)) uc.after = static_cast<i8>(h);
            return;
        }
        UndoCorner uc;
        uc.x = static_cast<i16>(x);
        uc.y = static_cast<i16>(y);
        uc.before = static_cast<i8>(m.corner(x, y));
        uc.after = static_cast<i8>(h);
        moves.push_back(uc);
    };
    for (i32 y = cy; y <= cy + size; ++y)
        for (i32 x = cx; x <= cx + size; ++x) move_to(x, y, m.corner(x, y) + delta);
    // Neighbours follow, breadth first, north, east, south, west.
    const int order[4] = {kEdgeN, kEdgeE, kEdgeS, kEdgeW};
    for (std::size_t i = 0; i < moves.size() && moves.size() <= 4096; ++i) {
        const UndoCorner cur = moves[i];
        for (const int e : order) {
            const i32 nx = cur.x + kEdgeDx[e];
            const i32 ny = cur.y + kEdgeDy[e];
            if (!m.has_corner(nx, ny)) continue;
            const i32 nh = height_of(nx, ny);
            if (delta > 0 && nh < cur.after - kMaxCornerStep) move_to(nx, ny, cur.after - kMaxCornerStep);
            else if (delta < 0 && nh > cur.after + kMaxCornerStep) move_to(nx, ny, cur.after + kMaxCornerStep);
        }
    }
    if (moves.size() > 4096) {
        problem(plan, Err::TooMany, cx, cy, -1);
        return;
    }
    i64 levels = 0;
    std::vector<u32> tiles;
    for (const UndoCorner& uc : moves) {
        PlanItem it;
        it.what = PlanWhat::Land;
        it.x = uc.x;
        it.y = uc.y;
        it.level = uc.after;
        it.d[0] = static_cast<i8>(uc.after - uc.before);
        const i32 index = static_cast<i32>(plan.items.size());
        plan.items.push_back(it);
        levels += abs_of(uc.after - uc.before);
        if (uc.x == 0 || uc.y == 0 || uc.x == m.width() || uc.y == m.height()) problem(plan, Err::OutOfMap, uc.x, uc.y, index); // the map's edge is fixed
        else if (uc.after < 0 || uc.after > kMaxHeight) problem(plan, Err::HeightLimit, uc.x, uc.y, index);
        for (i32 ty = uc.y - 1; ty <= uc.y; ++ty)
            for (i32 tx = uc.x - 1; tx <= uc.x; ++tx)
                if (m.has_tile(tx, ty)) tiles.push_back(m.tile_index(tx, ty));
    }
    std::sort(tiles.begin(), tiles.end());
    tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());
    i64 earth = 0;
    for (const u32 ti : tiles) {
        const i32 x = m.tile_x(ti);
        const i32 y = m.tile_y(ti);
        const Tile& t = m.tile_at(ti);
        i32 was[4];
        rules::corners_of(m, x, y, was);
        const i32 h[4] = {height_of(x, y), height_of(x + 1, y), height_of(x + 1, y + 1), height_of(x, y + 1)};
        const i32 lowest = min_of(min_of(h[0], h[1]), min_of(h[2], h[3]));
        const i32 highest = max_of(max_of(h[0], h[1]), max_of(h[2], h[3]));
        if ((t.flags & kTileBlocked) != 0) {
            problem(plan, Err::ObjectInTheWay, x, y, -1);
        } else if (t.ground == static_cast<u8>(Ground::Water)) {
            problem(plan, Err::WaterInTheWay, x, y, -1); // rivers and lakes keep their beds
        }
        if (t.formation != kFormNone) {
            const rules::Fit fit = rules::fit_ground_on(t, h, t.formation, t.formation_level);
            if (fit.err != Err::Ok) problem(plan, fit.err, x, y, -1, fit.n1, fit.n2);
            else earth += max_of<i64>(0, fit.price - rules::fit_ground_on(t, was, t.formation, t.formation_level).price);
        }
        if (t.bridge != kAxisNone) {
            const i32 tallest = t.bridge_kind < w.content->bridges.size() ? w.content->bridges[t.bridge_kind].max_height : kDeckHeightMax;
            if (t.bridge_level - highest < 1) problem(plan, Err::GroundTooHigh, x, y, -1, highest - t.bridge_level);
            else if (t.bridge_level - lowest > tallest) problem(plan, Err::BridgeTooHigh, x, y, -1, t.bridge_level - lowest, tallest);
        }
        if (t.tunnel != kAxisNone && lowest - t.tunnel_level < kBoreCoverMin) problem(plan, Err::NoCover, x, y, -1, lowest - t.tunnel_level);
    }
    plan.cost = kTerraformUnit * levels + earth;
    plan.cost_earth = plan.cost;
}

} // namespace build_impl

bool build_handles(CmdType t) {
    switch (t) {
    case CmdType::LayTrack:
    case CmdType::LiftTrack:
    case CmdType::BuildPlatform:
    case CmdType::BuildDepot:
    case CmdType::RemoveDepot:
    case CmdType::CreateTown:
    case CmdType::SetSignals:
    case CmdType::SetRail:
    case CmdType::SetTier:
    case CmdType::ShapeLand:
    case CmdType::SetRoad:
    case CmdType::PlanRoad:
    case CmdType::PlanBlock:
    case CmdType::PlanReserve:
    case CmdType::PlaceIndustry:
    case CmdType::Undo:
    case CmdType::SetRules: return true;
    default: break;
    }
    return false;
}

// Plans the command and, when `exec` is set and the plan has no problem, applies it.
Plan build_command(World& w, const Command& c, bool exec) {
    using namespace build_impl;
    Plan plan;
    if (c.company >= kMaxCompanies || !w.companies[c.company].active) {
        problem(plan, Err::BadArgument, -1, -1, -1);
        return plan;
    }
    Overlay ov{w.map, {}};
    switch (c.type) {
    case CmdType::LayTrack: {
        plan_lay_track(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok()) {
            UndoRecord rec;
            apply_overlay(w, ov, true, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::ShapeLand: {
        std::vector<UndoCorner> moves;
        plan_shape_land(w, c, plan, moves);
        finish_money(w, c, plan);
        if (exec && plan.ok()) {
            UndoRecord rec;
            for (const UndoCorner& uc : moves) w.map.set_corner(uc.x, uc.y, uc.after);
            rec.corners = moves;
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            ++w.land_revision;
            world_event(w, EventType::LandChanged, 0, 0);
        }
        break;
    }
    case CmdType::Undo: {
        i32 which = -1;
        plan_undo(w, c, plan, which);
        finish_money(w, c, plan);
        if (exec && plan.ok()) apply_undo(w, which);
        break;
    }
    case CmdType::LiftTrack: {
        plan_lift_track(w, c, plan, ov);
        scale_plan(w, plan);
        plan.available = w.companies[c.company].unlimited ? (static_cast<i64>(1) << 60) : w.companies[c.company].money;
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::SetRail: {
        plan_rail(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::SetSignals: {
        plan_signals(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok() && !ov.changed.empty()) {
            UndoRecord rec;
            apply_overlay(w, ov, false, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
        }
        break;
    }
    case CmdType::BuildPlatform: {
        PlatformPlan pp;
        plan_platform(w, c, plan, ov, pp);
        finish_money(w, c, plan);
        if (exec && plan.ok() && !pp.tiles.empty()) {
            u32 id = pp.station;
            if (id == kNoId) {
                Station st;
                st.owner = c.company;
                st.ref_tile = pp.tiles[0];
                st.town = nearest_town(w, w.map.tile_x(pp.tiles[0]), w.map.tile_y(pp.tiles[0]), kTownReachTiles);
                for (StationCargo& sc : st.cargo) sc.rating = tier_rating_start(w);
                // Named after its town; a second station there gets a number.
                u32 same_town = 0;
                for (u32 i = 0; i < w.stations.slot_count(); ++i)
                    if (w.stations.alive_at(i) && w.stations.at(i).town == st.town && st.town != kNoId) ++same_town;
                const Town* town = w.towns.get(st.town);
                id = w.stations.create(st);
                Station* made = w.stations.get(id);
                if (town != nullptr) made->name = same_town == 0 ? town->name : numbered((town->name + " ").c_str(), same_town + 1);
                else made->name = numbered("Station ", pool_index(id) + 1);
            }
            Station* st = w.stations.get(id);
            for (auto& ch : ov.changed) {
                if (ch.second.station != 0xFFFF) continue;
                ch.second.station = static_cast<u16>(pool_index(id) + 1);
                ch.second.flags = static_cast<u8>(ch.second.flags | kTilePlatformA | kTilePlatformB);
                std::size_t pos = 0;
                while (pos < st->tiles.size() && st->tiles[pos] < ch.first) ++pos;
                st->tiles.insert(st->tiles.begin() + static_cast<std::ptrdiff_t>(pos), ch.first);
            }
            UndoRecord rec;
            if (pp.station == kNoId) rec.station = id; // it made the station: undoing it unmakes it
            apply_overlay(w, ov, true, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            station_update_acceptance(w, pool_index(id));
            plan.id = id;
        }
        break;
    }
    case CmdType::BuildDepot: {
        plan_depot(w, c, plan, ov);
        finish_money(w, c, plan);
        if (exec && plan.ok()) {
            Depot d;
            d.owner = c.company;
            d.tile = w.map.tile_index(c.a[0], c.a[1]);
            d.entry = static_cast<u8>(c.a[2]);
            const u32 id = w.depots.create(d);
            w.depots.get(id)->name = numbered("Depot ", pool_index(id) + 1);
            ov.edit(d.tile).depot = static_cast<u16>(pool_index(id) + 1);
            UndoRecord rec;
            rec.depot = id;
            apply_overlay(w, ov, true, &rec);
            book_construction(w, c.company, plan.cost);
            keep_undo(w, rec, c, plan.cost);
            plan.id = id;
        }
        break;
    }
    case CmdType::RemoveDepot: {
        const u32 id = static_cast<u32>(c.a[0]);
        const Depot* d = w.depots.get(id);
        if (d == nullptr || d->owner != c.company) {
            problem(plan, d == nullptr ? Err::NoSuchEntity : Err::NotOwner, -1, -1, -1);
            break;
        }
        const i32 x = w.map.tile_x(d->tile);
        const i32 y = w.map.tile_y(d->tile);
        bool busy = any_reserved(w, d->tile, kLayerSurface);
        for (u32 i = 0; i < w.trains.slot_count() && !busy; ++i)
            busy = w.trains.alive_at(i) && w.trains.at(i).state == TrainState::InDepot && w.trains.at(i).depot == id;
        if (busy) {
            problem(plan, Err::TrainInTheWay, x, y, -1);
            break;
        }
        if (exec) {
            Tile& e = ov.edit(d->tile);
            e.track = 0;
            e.formation = kFormNone;
            e.formation_level = 0;
            e.depot = 0;
            if (e.bridge == kAxisNone && e.tunnel == kAxisNone) e.owner = 0xFF;
            w.depots.destroy(id);
            apply_overlay(w, ov, false);
        }
        break;
    }
    case CmdType::PlaceIndustry: {
        const Map& m = w.map;
        const i32 type = c.a[0];
        const i32 x0 = c.a[1];
        const i32 y0 = c.a[2];
        if (type < 0 || type >= static_cast<i32>(w.content->industries.size())) {
            problem(plan, Err::UnknownType, x0, y0, -1);
            break;
        }
        const IndustryType& it = w.content->industries[static_cast<std::size_t>(type)];
        if (x0 < 1 || y0 < 1 || x0 + it.fp_w >= m.width() || y0 + it.fp_h >= m.height()) {
            problem(plan, Err::OutOfMap, x0, y0, -1);
            break;
        }
        i32 lo = kMaxHeight;
        i32 hi = 0;
        for (i32 y = y0; y <= y0 + it.fp_h; ++y)
            for (i32 x = x0; x <= x0 + it.fp_w; ++x) {
                lo = min_of(lo, m.corner(x, y));
                hi = max_of(hi, m.corner(x, y));
            }
        for (i32 y = y0; y < y0 + it.fp_h; ++y) {
            for (i32 x = x0; x < x0 + it.fp_w; ++x) {
                const Tile& t = m.tile(x, y);
                if ((t.flags & kTileBlocked) != 0) problem(plan, Err::ObjectInTheWay, x, y, -1);
                else if (t.track != 0 || t.station != 0 || t.depot != 0 || t.bridge != kAxisNone) problem(plan, Err::TrackInTheWay, x, y, -1);
                else if (t.ground == static_cast<u8>(Ground::Water)) problem(plan, Err::WaterInTheWay, x, y, -1);
            }
        }
        if (hi - lo > 3) problem(plan, Err::NeedsFlatLand, x0, y0, -1, hi - lo); // a yard levels up to 3 m
        if (!plan.ok() || !exec) break;
        Industry ind;
        ind.type = static_cast<u16>(type);
        ind.x = x0;
        ind.y = y0;
        ind.level = hi;
        ind.town = nearest_town(w, x0 + it.fp_w / 2, y0 + it.fp_h / 2, 4 * kTownReachTiles);
        const Town* town = w.towns.get(ind.town);
        ind.name = town != nullptr ? town->name + " " + it.name : it.name;
        plan.id = w.industries.create(std::move(ind));
        std::vector<u32> tiles;
        for (i32 y = y0; y < y0 + it.fp_h; ++y) {
            for (i32 x = x0; x < x0 + it.fp_w; ++x) {
                Tile& t = w.map.tile(x, y);
                t.flags = static_cast<u8>(t.flags | kTileBlocked);
                tiles.push_back(m.tile_index(x, y));
            }
        }
        clear_loose_objects(w, tiles, nullptr);
        for (u32 s = 0; s < w.stations.slot_count(); ++s)
            if (w.stations.alive_at(s)) station_update_acceptance(w, s);
        ++w.land_revision;
        ++w.meta_revision;
        world_event(w, EventType::LandChanged, 0, 0);
        break;
    }
    case CmdType::SetRoad: {
        const Map& m = w.map;
        const i32 x = c.a[0];
        const i32 y = c.a[1];
        if (!m.has_tile(x, y)) {
            problem(plan, Err::OutOfMap, x, y, -1);
            break;
        }
        if (c.a[2] < 0 || c.a[2] > kRoadArterial || c.a[3] < 0 || c.a[3] > 15 || c.a[4] < 0 || c.a[4] > kSurfaceMarked) {
            problem(plan, Err::BadArgument, x, y, -1);
            break;
        }
        const Tile& t = m.tile(x, y);
        const u16 road = c.a[2] == 0 ? static_cast<u16>(0) : make_road(c.a[2], c.a[3], c.a[4]);
        if (road != 0 && !road_track_compatible(road, t.track)) {
            problem(plan, Err::TrackInTheWay, x, y, -1); // only a level crossing: straight track across a straight road
            break;
        }
        if (road != 0 && (t.flags & kTileBlocked) != 0) {
            problem(plan, Err::ObjectInTheWay, x, y, -1);
            break;
        }
        if (exec) {
            w.map.tile(x, y).road = road;
            ++w.land_revision;
            world_event(w, EventType::LandChanged, 0, 0);
        }
        break;
    }
    case CmdType::PlanRoad:
    case CmdType::PlanBlock:
    case CmdType::PlanReserve: {
        Town* town = w.towns.get(static_cast<u32>(c.a[0]));
        if (town == nullptr) {
            problem(plan, Err::NoSuchEntity, -1, -1, -1);
            break;
        }
        const Map& m = w.map;
        if (c.type == CmdType::PlanRoad) {
            if (!m.has_tile(c.a[1], c.a[2]) || c.a[3] < 1 || c.a[3] > kRoadArterial || c.a[4] < 0 || c.a[4] > 15 || c.a[5] < 0) {
                problem(plan, m.has_tile(c.a[1], c.a[2]) ? Err::BadArgument : Err::OutOfMap, c.a[1], c.a[2], -1);
                break;
            }
            if (exec) {
                PlanRoad pr;
                pr.x = static_cast<i16>(c.a[1]);
                pr.y = static_cast<i16>(c.a[2]);
                pr.road = make_road(c.a[3], c.a[4], kSurfaceEarth);
                pr.opens_at = static_cast<u32>(c.a[5]);
                town->plan_roads.push_back(pr);
            }
            break;
        }
        const i32 x0 = min_of(c.a[1], c.a[3]);
        const i32 y0 = min_of(c.a[2], c.a[4]);
        const i32 x1 = max_of(c.a[1], c.a[3]);
        const i32 y1 = max_of(c.a[2], c.a[4]);
        const i32 kinds = c.type == CmdType::PlanBlock ? static_cast<i32>(kPlotKinds) : static_cast<i32>(kReserveKinds);
        if (!m.has_tile(x0, y0) || !m.has_tile(x1, y1) || c.a[5] < 0 || c.a[5] >= kinds) {
            problem(plan, m.has_tile(x0, y0) && m.has_tile(x1, y1) ? Err::BadArgument : Err::OutOfMap, x0, y0, -1);
            break;
        }
        if (exec) {
            PlanArea a;
            a.x0 = static_cast<i16>(x0);
            a.y0 = static_cast<i16>(y0);
            a.x1 = static_cast<i16>(x1);
            a.y1 = static_cast<i16>(y1);
            a.kind = static_cast<u8>(c.a[5]);
            (c.type == CmdType::PlanBlock ? town->plan_blocks : town->plan_reserves).push_back(a);
        }
        break;
    }
    case CmdType::CreateTown: {
        if (!w.map.has_tile(c.a[0], c.a[1])) {
            problem(plan, Err::OutOfMap, c.a[0], c.a[1], -1);
            break;
        }
        if (exec) {
            Town t;
            t.cx = c.a[0];
            t.cy = c.a[1];
            std::size_t n = 0;
            while (n < sizeof(c.text) && c.text[n] != 0) ++n;
            t.name.assign(c.text, n);
            plan.id = w.towns.create(std::move(t));
            ++w.meta_revision;
        }
        break;
    }
    case CmdType::SetTier: {
        if (c.a[0] < 0 || c.a[0] >= static_cast<i32>(w.content->tiers.size())) {
            problem(plan, Err::BadArgument, -1, -1, -1);
            break;
        }
        if (exec) {
            w.tier = static_cast<u8>(c.a[0]);
            // At the start of a game (nothing spent yet) the companies get the tier's starting cash.
            const TierRules* t = w.tier_rules();
            for (Company& co : w.companies)
                if (w.tick == 0 && co.active && !co.unlimited && co.total.expenses() == 0 && co.total.income == 0 && t != nullptr) co.money = t->start_money;
        }
        break;
    }
    case CmdType::SetRules: {
        if (c.a[0] < 0 || c.a[0] > 1) {
            problem(plan, Err::BadArgument, -1, -1, -1);
            break;
        }
        if (exec) w.signalling = static_cast<u8>(c.a[0]);
        break;
    }
    default: break;
    }
    return plan;
}

u32 town_nearest(const World& w, i32 x, i32 y) { return build_impl::nearest_town(w, x, y, balance::kTownReachTiles); }

// A house joins the nearest town when it is placed, and leaves it when it is removed.
void town_adopt_object(World& w, u32 object_id, i32 reach) {
    const MapObject* o = w.map.objects.get(object_id);
    if (o == nullptr) return;
    const ObjectType& type = w.content->objects[o->type];
    if (type.population == 0 && type.accept_passengers == 0 && type.accept_mail == 0) return;
    const i32 tx = min_of(o->x_mm / kTileMm, w.map.width() - 1);
    const i32 ty = min_of(o->y_mm / kTileMm, w.map.height() - 1);
    Town* t = w.towns.get(build_impl::nearest_town(w, tx, ty, reach));
    if (t == nullptr) return;
    for (const House& had : t->houses)
        if (had.object == object_id) return;
    House h;
    h.object = object_id;
    h.tile = w.map.tile_index(tx, ty);
    h.population = type.population;
    h.built = static_cast<i16>(w.tick == 0 ? 0 : w.cal.year); // the map's own: a year its type was built in (towns.cpp)
    // Kept in the order of the objects, so that a map loads to the same town however it was made.
    std::size_t pos = t->houses.size();
    while (pos > 0 && t->houses[pos - 1].object > object_id) --pos;
    t->houses.insert(t->houses.begin() + static_cast<std::ptrdiff_t>(pos), h);
    t->population += type.population;
}

void town_drop_object(World& w, u32 object_id) {
    for (u32 i = 0; i < w.towns.slot_count(); ++i) {
        if (!w.towns.alive_at(i)) continue;
        Town& t = w.towns.at(i);
        for (std::size_t k = 0; k < t.houses.size(); ++k) {
            if (t.houses[k].object != object_id) continue;
            t.population -= t.houses[k].population;
            t.houses.erase(t.houses.begin() + static_cast<std::ptrdiff_t>(k));
            return;
        }
    }
}

} // namespace wb
