// Train movement: speed control, reservation of the track ahead, stopping at
// platforms and dwelling. See docs/core/design.md, "Trains".
#include <vector>

#include "sim_internal.h"

namespace wb {

namespace train_impl {

constexpr i64 kHeadGapMm = 3000;       // kept between the head and track another train holds
constexpr i64 kReserveMarginMm = 8000; // reserved beyond the braking distance
constexpr i64 kReleaseSlackMm = 1000;  // the tail clears a piece by this much before it is released
constexpr u32 kHistorySteps = 6;       // path steps kept behind the tail (the renderer needs the curve there)
constexpr u32 kTrimBatch = 32;
constexpr i64 kBrakeCurvePercent = 85; // planned braking uses this share of the brake force
constexpr u32 kWhistleLeadTicks = 45;  // the whistle sounds this long before departure
constexpr i64 kStartingBelowMmS = 2500;
constexpr u32 kRouteRetryTicks = 90;
constexpr i64 kRollingMnPerKg = 20;    // rolling resistance, millinewtons per kilogram
constexpr i64 kDragDivisor = 167;      // air drag in mN = v_mm_s^2 / 167  (about 6 N per (m/s)^2)
// Weight along the slope: 9810 mN/kg, scaled by 0.16 so that the steepest
// track (1 level per tile, 12.5 %) pulls like a 2 % gradient on a real railway.
constexpr i64 kGradeMnPerKg = 1570;

// The tail: path step and offset `length` mm behind the head.
void tail_position(const Train& t, i64 length, u32& idx, i64& off) {
    i64 behind = t.head_off;
    idx = t.head_idx;
    while (behind < length && idx > 0) {
        --idx;
        behind += t.path[idx].len;
    }
    off = behind > length ? behind - length : 0;
}

void trim_history(Train& t) {
    if (t.tail_idx <= kHistorySteps + kTrimBatch) return;
    const u32 cut = t.tail_idx - kHistorySteps;
    t.path.erase(t.path.begin(), t.path.begin() + static_cast<std::ptrdiff_t>(cut));
    t.head_idx -= cut;
    t.tail_idx -= cut;
    t.res_idx -= cut;
    for (Leg& l : t.legs) {
        l.run_first = l.run_first >= cut ? l.run_first - cut : 0;
        l.run_last = l.run_last >= cut ? l.run_last - cut : 0;
        l.stop_idx = l.stop_idx >= cut ? l.stop_idx - cut : 0;
    }
}

} // namespace train_impl

void train_update_stops(Train& t) {
    const i64 length = t.spec.length_mm;
    for (u32 k = 0; k < t.leg_count; ++k) {
        Leg& l = t.legs[k];
        i64 run_len = 0;
        for (u32 i = l.run_first; i <= l.run_last; ++i) run_len += t.path[i].len;
        // Centred on the platform; a train longer than the platform stops with its head at the far end.
        i64 c = length <= run_len ? (run_len + length) / 2 : run_len;
        u32 idx = l.run_first;
        while (idx < l.run_last && c > t.path[idx].len) {
            c -= t.path[idx].len;
            ++idx;
        }
        l.stop_idx = idx;
        l.stop_off = static_cast<i32>(min_of<i64>(c, t.path[idx].len));
    }
}

void train_release_all(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo) return;
    for (u32 k = t.tail_idx; k <= t.res_idx && k < t.path.size(); ++k) w.res.release(t.path[k].ref, index);
}

void train_reset_route(World& w, u32 index) {
    Train& t = w.trains.at(index);
    if (t.state == TrainState::Limbo) return;
    if (t.leg_count > 0) t.next_stop = t.legs[0].stop;
    t.leg_count = 0;
    if (t.path.size() > static_cast<std::size_t>(t.res_idx) + 1) t.path.resize(static_cast<std::size_t>(t.res_idx) + 1);
    t.retry_in = 0;
}

void trains_on_track_change(World& w) {
    const Map& m = w.map;
    for (u32 i = 0; i < w.trains.slot_count(); ++i) {
        if (!w.trains.alive_at(i)) continue;
        Train& t = w.trains.at(i);
        if (t.state == TrainState::Limbo) continue;
        bool broken = false;
        for (std::size_t k = static_cast<std::size_t>(t.res_idx) + 1; k < t.path.size() && !broken; ++k) {
            RefList next;
            successors(m, t.path[k - 1].ref, next);
            bool linked = false;
            for (int j = 0; j < next.n; ++j) linked = linked || next.v[j] == t.path[k].ref;
            if (!linked) broken = true;
        }
        const Line* line = w.lines.get(t.line);
        for (u32 k = 0; k < t.leg_count && !broken; ++k) {
            const Leg& l = t.legs[k];
            if (line == nullptr || l.stop >= line->stops.size() || !w.stations.valid(line->stops[l.stop].station)) {
                broken = true;
                break;
            }
            const u16 tag = static_cast<u16>(pool_index(line->stops[l.stop].station) + 1);
            for (u32 s = l.run_first; s <= l.run_last && !broken; ++s) {
                const PieceRef r = t.path[s].ref;
                const Tile& tile = m.tile_at(ref_tile(r));
                if (ref_layer(r) != kLayerSurface || tile.station != tag || tile.track != piece_bit(ref_piece(r))) broken = true;
            }
        }
        if (broken) {
            train_reset_route(w, i);
        } else if (static_cast<std::size_t>(t.head_idx) + 1 < t.path.size()) {
            // Nearby edits can change how sharp the curves ahead are.
            finish_path_steps(m, t.path, static_cast<std::size_t>(t.head_idx) + 1, static_cast<std::size_t>(t.head_idx) + 1);
            train_update_stops(t);
        }
    }
}

void train_on_placed(World& w, u32 index) {
    Train& t = w.trains.at(index);
    const Map& m = w.map;
    const Line* line = w.lines.get(t.line);
    t.state = TrainState::Idle;
    if (line == nullptr || line->stops.empty()) return;
    t.state = TrainState::Running;
    const PieceRef head = t.path[t.head_idx].ref;
    const u32 head_tile = ref_tile(head);
    const Tile& tile = m.tile_at(head_tile);
    if (ref_layer(head) != kLayerSurface || tile.station == 0 || tile.track != piece_bit(ref_piece(head))) return;
    // Standing at a platform of one of the line's stops: begin by dwelling there.
    for (std::size_t k = 0; k < line->stops.size(); ++k) {
        const LineStop& stop = line->stops[k];
        const Station* st = w.stations.get(stop.station);
        if (st == nullptr || tile.station != pool_index(stop.station) + 1) continue;
        std::vector<PlatformRun> runs;
        w.station_runs(*st, runs);
        for (std::size_t ri = 0; ri < runs.size(); ++ri) {
            const PlatformRun& run = runs[ri];
            if (axis_piece(run.axis) != ref_piece(head)) continue;
            const i32 pos = run.axis == kAxisEW ? m.tile_x(head_tile) - m.tile_x(run.first_tile)
                                                : m.tile_y(head_tile) - m.tile_y(run.first_tile);
            const bool same_row = run.axis == kAxisEW ? m.tile_y(head_tile) == m.tile_y(run.first_tile)
                                                      : m.tile_x(head_tile) == m.tile_x(run.first_tile);
            if (!same_row || pos < 0 || pos >= run.tiles) continue;
            if (stop.platform != 0 && static_cast<std::size_t>(stop.platform - 1) != ri) continue;
            // Extend the path to the end of the platform so the next leg starts there.
            const i32 remaining = ref_dir(head) == 0 ? run.tiles - 1 - pos : pos;
            const Edge e = ref_exit_edge(head);
            i32 x = m.tile_x(head_tile);
            i32 y = m.tile_y(head_tile);
            const std::size_t old_size = t.path.size();
            for (i32 n = 0; n < remaining; ++n) {
                x += kEdgeDx[e];
                y += kEdgeDy[e];
                PathStep s;
                s.ref = make_ref(m.tile_index(x, y), kLayerSurface, ref_piece(head), ref_dir(head));
                t.path.push_back(s);
            }
            finish_path_steps(m, t.path, old_size, static_cast<std::size_t>(t.head_idx) + 1);
            t.state = TrainState::Dwelling;
            t.dwell_left = stop.dwell_ticks;
            t.last_station = stop.station;
            t.next_stop = static_cast<u16>((k + 1) % line->stops.size());
            return;
        }
    }
}

void train_step(World& w, u32 index) {
    using namespace train_impl;
    Train& t = w.trains.at(index);
    t.last_move_q = 0;
    if (t.state == TrainState::Limbo) return;
    const Line* line = w.lines.get(t.line);
    const bool has_line = line != nullptr && !line->stops.empty();
    const u32 id = w.trains.id_at(index);

    // Keep two legs planned: the one being run and the one after it.
    if (has_line && t.leg_count < 2) {
        if (t.retry_in > 0) --t.retry_in;
        else if (!train_plan_leg(w, index)) t.retry_in = kRouteRetryTicks;
    }

    if (t.state == TrainState::Dwelling) {
        if (t.dwell_left > 0) {
            --t.dwell_left;
            if (t.dwell_left == kWhistleLeadTicks) world_event(w, EventType::TrainWhistle, id, 0);
            return;
        }
        if (!has_line) {
            t.state = TrainState::Idle;
        } else if (t.leg_count == 0) {
            return; // waits at the platform until there is somewhere to go
        } else {
            world_event(w, EventType::TrainDeparted, id, t.last_station);
            t.state = TrainState::Starting;
        }
    }

    const TrainSpec& sp = t.spec;
    const i64 length = sp.length_mm;
    const i64 brake = max_of<i64>(1, (static_cast<i64>(sp.brake_mm_s2) * kBrakeCurvePercent) / 100);
    const i64 v_now = mm_s_from_speed_q(t.speed_q);
    const i64 brake_dist = (v_now * v_now) / (2 * brake);
    const i64 tick_move = (t.speed_q >> 16) + 2;
    const i64 horizon = brake_dist + 2 * tick_move + kReserveMarginMm;
    const bool has_leg = t.leg_count > 0;
    const std::size_t path_size = t.path.size();

    i64 cap = sp.max_speed_mm_s;
    if (line != nullptr && line->speed_limit_mm_s > 0) cap = min_of<i64>(cap, line->speed_limit_mm_s);
    i64 vmax2 = cap * cap;

    // Curves the train is standing on.
    {
        i64 behind = t.head_off;
        for (u32 k = t.head_idx;; --k) {
            if (t.path[k].kink != 0 && behind <= length) {
                const i64 v = kink_speed_limit_mm_s(t.path[k].kink);
                vmax2 = min_of(vmax2, v * v);
            }
            if (k == 0 || behind > length) break;
            behind += t.path[k - 1].len;
        }
    }

    // Curves and the stop ahead, within braking distance.
    i64 d_stop = -1;
    if (has_leg) {
        const Leg& leg = t.legs[0];
        if (leg.stop_idx < t.head_idx) d_stop = 0;
        else if (leg.stop_idx == t.head_idx) d_stop = max_of<i64>(0, static_cast<i64>(leg.stop_off) - t.head_off);
    }
    {
        i64 d = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
        for (std::size_t k = static_cast<std::size_t>(t.head_idx) + 1; k < path_size && d <= horizon; ++k) {
            if (t.path[k].kink != 0) {
                const i64 v = kink_speed_limit_mm_s(t.path[k].kink);
                vmax2 = min_of(vmax2, v * v + 2 * brake * d);
            }
            if (has_leg && d_stop < 0 && k == t.legs[0].stop_idx) d_stop = d + t.legs[0].stop_off;
            d += t.path[k].len;
        }
    }

    // Reserve the track ahead, as far as the train needs to be able to stop.
    i64 frontier = static_cast<i64>(t.path[t.head_idx].len) - t.head_off;
    for (u32 k = t.head_idx + 1; k <= t.res_idx; ++k) frontier += t.path[k].len;
    i64 want = has_leg ? horizon + kHeadGapMm : brake_dist + 2 * tick_move + kHeadGapMm;
    if (d_stop >= 0) want = min_of(want, d_stop);
    bool blocked = false;
    while (frontier < want && static_cast<std::size_t>(t.res_idx) + 1 < path_size) {
        if (!w.res.try_reserve(t.path[t.res_idx + 1].ref, index)) {
            blocked = true;
            break;
        }
        ++t.res_idx;
        frontier += t.path[t.res_idx].len;
    }
    i64 d_limit = blocked ? max_of<i64>(0, frontier - kHeadGapMm) : frontier;
    if (d_stop >= 0) d_limit = min_of(d_limit, d_stop);
    vmax2 = min_of(vmax2, 2 * brake * d_limit);
    if (!has_leg) vmax2 = 0; // nowhere to go: come to a stand
    const i64 v_allowed_q = speed_q_from_mm_s(isqrt64(vmax2));

    // Forces. Units: millinewtons, kilograms, mm/s.
    u32 tail_idx = 0;
    i64 tail_off = 0;
    tail_position(t, length, tail_idx, tail_off);
    const i64 z_head = path_height_mm(w.map, t.path[t.head_idx], t.head_off);
    const i64 z_tail = path_height_mm(w.map, t.path[tail_idx], static_cast<i32>(tail_off));
    i64 force = 0;
    if (sp.power_w > 0) {
        const i64 effort = sp.tractive_n * 1000;
        force = v_now > 0 ? min_of(effort, (sp.power_w * 1000000) / v_now) : effort;
    }
    const i64 resist = sp.mass_kg * kRollingMnPerKg + (v_now * v_now) / kDragDivisor;
    const i64 grade = (sp.mass_kg * kGradeMnPerKg * (z_head - z_tail)) / max_of<i64>(length, 1);
    const i64 accel = (force - resist - grade) / sp.mass_kg; // mm/s^2
    i64 vq = t.speed_q + (accel * 65536) / (kTicksPerSecond * kTicksPerSecond);
    if (vq < 0) vq = 0;
    bool braking = false;
    if (vq > v_allowed_q) {
        const i64 full_brake_q = (static_cast<i64>(sp.brake_mm_s2) * 65536) / (kTicksPerSecond * kTicksPerSecond);
        vq = min_of(vq, max_of(v_allowed_q, t.speed_q - full_brake_q));
        braking = vq < t.speed_q;
    }

    // Move.
    const u32 old_frac = t.frac_q;
    const i64 pos_q = static_cast<i64>(t.frac_q) + vq;
    i64 move = pos_q >> 16;
    u32 frac = static_cast<u32>(pos_q & 0xFFFF);
    if (move >= d_limit) {
        move = d_limit;
        frac = 0;
        vq = 0;
    }
    const bool arrived = has_leg && d_stop >= 0 && move >= d_stop && line != nullptr && t.legs[0].stop < line->stops.size();
    const i32 old_speed = t.speed_q;
    t.speed_q = static_cast<i32>(vq);
    t.frac_q = frac;
    t.head_off += static_cast<i32>(move);
    while (t.head_off > t.path[t.head_idx].len && t.head_idx < t.res_idx) {
        t.head_off -= t.path[t.head_idx].len;
        ++t.head_idx;
    }
    t.odometer_mm += move;
    t.last_move_q = static_cast<i32>((move << 16) + static_cast<i64>(frac) - static_cast<i64>(old_frac));

    // Let go of the track behind the tail.
    tail_position(t, length, tail_idx, tail_off);
    u32 keep = tail_idx;
    if (tail_off < kReleaseSlackMm && keep > 0) --keep;
    while (t.tail_idx < keep) {
        w.res.release(t.path[t.tail_idx].ref, index);
        ++t.tail_idx;
    }
    trim_history(t);

    if (arrived) {
        const Leg leg = t.legs[0];
        const LineStop& stop = line->stops[leg.stop];
        t.speed_q = 0;
        t.frac_q = 0;
        t.last_station = stop.station;
        t.dwell_left = stop.dwell_ticks;
        t.state = TrainState::Dwelling;
        t.legs[0] = t.legs[1];
        --t.leg_count;
        world_event(w, EventType::TrainArrived, id, stop.station);
        return;
    }
    if (t.speed_q == 0 && move == 0) {
        if (!has_leg) t.state = has_line ? TrainState::NoRoute : TrainState::Idle;
        else if (blocked) t.state = TrainState::Blocked;
        else t.state = TrainState::Starting;
    } else if (braking) {
        t.state = TrainState::Braking;
    } else if (t.speed_q >= old_speed && mm_s_from_speed_q(t.speed_q) < kStartingBelowMmS) {
        t.state = TrainState::Starting;
    } else {
        t.state = TrainState::Running;
    }
}

} // namespace wb
