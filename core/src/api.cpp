#include "wb/api.h"

#include <utility>

#include "wb/mapfile.h"

namespace wb {

namespace api_impl {
constexpr u32 kHistorySteps = 5; // path steps copied behind the tail and ahead of the head
constexpr std::size_t kMaxPendingEvents = 100000;
} // namespace api_impl

Sim::Sim(ContentPtr content) : content_(std::move(content)) {
    world_.init(content_, 1, 1, 0, 0);
    publish();
}

bool Sim::load_map(std::string_view map_text, std::string* err) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    World loaded;
    if (!map_load_text(loaded, content_, map_text, err)) return false;
    loaded.log = world_.log;
    world_ = std::move(loaded);
    map_snapshot_.reset();
    publish_locked();
    return true;
}

bool Sim::load_state(const u8* data, std::size_t size, std::string* err) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    if (!world_.load_snapshot(data, size, content_, err)) return false;
    map_snapshot_.reset();
    publish_locked();
    return true;
}

void Sim::new_world(i32 width, i32 height, i32 base_level, u64 seed) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    world_.init(content_, width, height, base_level, seed);
    map_snapshot_.reset();
    publish_locked();
}

void Sim::step(int ticks) {
    std::lock_guard<std::mutex> lock(world_mutex_);
    {
        std::lock_guard<std::mutex> out_lock(out_mutex_);
        for (const Command& c : inbox_) world_.submit(c);
        inbox_.clear();
    }
    for (int i = 0; i < ticks; ++i) world_.step();
    publish_locked();
}

void Sim::submit(const Command& c) {
    std::lock_guard<std::mutex> lock(out_mutex_);
    inbox_.push_back(c);
}

CmdResult Sim::validate(const Command& c) const {
    std::lock_guard<std::mutex> lock(world_mutex_);
    return world_.validate(c);
}

Plan Sim::plan(const Command& c) const {
    std::lock_guard<std::mutex> lock(world_mutex_);
    return world_.plan(c);
}

std::shared_ptr<const Snapshot> Sim::snapshot() const {
    std::lock_guard<std::mutex> lock(out_mutex_);
    return snapshot_;
}

void Sim::drain_events(std::vector<Event>& out) {
    std::lock_guard<std::mutex> lock(out_mutex_);
    out.insert(out.end(), events_.begin(), events_.end());
    events_.clear();
}

u64 Sim::state_hash() const {
    std::lock_guard<std::mutex> lock(world_mutex_);
    return world_.hash();
}

void Sim::save_state(std::vector<u8>& out) const {
    std::lock_guard<std::mutex> lock(world_mutex_);
    world_.save_snapshot(out);
}

u32 Sim::tick() const {
    std::lock_guard<std::mutex> lock(out_mutex_);
    return snapshot_ != nullptr ? snapshot_->tick : 0;
}

void Sim::publish() {
    std::lock_guard<std::mutex> lock(world_mutex_);
    publish_locked();
}

void Sim::publish_locked() {
    using namespace api_impl;
    std::shared_ptr<const MapSnapshot> map_snap = map_snapshot_;
    const bool stale = map_snap == nullptr || map_snap->land_revision != world_.land_revision || map_snap->track_revision != world_.track_revision ||
                       map_snap->meta_revision != world_.meta_revision;
    if (stale) {
        auto fresh = std::make_shared<MapSnapshot>();
        fresh->land_revision = world_.land_revision;
        fresh->track_revision = world_.track_revision;
        fresh->meta_revision = world_.meta_revision;
        fresh->map = world_.map;
        fresh->content = world_.content;
        for (u32 i = 0; i < world_.stations.slot_count(); ++i) {
            if (!world_.stations.alive_at(i)) continue;
            const Station& s = world_.stations.at(i);
            StationView v;
            v.id = world_.stations.id_at(i);
            v.name = s.name;
            v.owner = s.owner;
            v.tiles = s.tiles;
            fresh->stations.push_back(std::move(v));
        }
        for (u32 i = 0; i < world_.lines.slot_count(); ++i) {
            if (!world_.lines.alive_at(i)) continue;
            const Line& l = world_.lines.at(i);
            LineView v;
            v.id = world_.lines.id_at(i);
            v.name = l.name;
            v.owner = l.owner;
            v.speed_limit_mm_s = l.speed_limit_mm_s;
            v.stops = l.stops;
            fresh->lines.push_back(std::move(v));
        }
        map_snap = std::move(fresh);
    }

    auto snap = std::make_shared<Snapshot>();
    snap->tick = world_.tick;
    snap->year = world_.cal.year;
    snap->day_of_year = world_.cal.day_of_year();
    calendar_month_day(snap->day_of_year, snap->month, snap->day);
    snap->year_q16 = world_.cal.year_q16();
    snap->season_q16 = world_.cal.season_q16();
    snap->ticks_per_year = world_.cal.den;
    snap->calendar_frozen = world_.cal.frozen;
    snap->map = map_snap;
    for (int i = 0; i < kMaxCompanies; ++i) {
        const Company& c = world_.companies[i];
        snap->companies[i].active = c.active;
        snap->companies[i].unlimited = c.unlimited;
        snap->companies[i].money = c.money;
        snap->companies[i].name = c.name;
    }
    snap->trains.reserve(world_.trains.live_count());
    for (u32 i = 0; i < world_.trains.slot_count(); ++i) {
        if (!world_.trains.alive_at(i)) continue;
        const Train& t = world_.trains.at(i);
        if (t.state == TrainState::Limbo || t.path.empty()) continue;
        present::TrainView v;
        v.id = world_.trains.id_at(i);
        v.state = static_cast<u8>(t.state);
        v.owner = t.owner;
        v.line = t.line;
        v.station = t.last_station;
        v.vehicles = t.vehicles;
        // Only the stretch of path the train is on, with a little context for the curves.
        const u32 first = t.tail_idx > kHistorySteps ? t.tail_idx - kHistorySteps : 0;
        const u32 last = min_of<u32>(static_cast<u32>(t.path.size()), t.head_idx + kHistorySteps + 1);
        v.path.assign(t.path.begin() + first, t.path.begin() + last);
        v.head_idx = t.head_idx - first;
        v.head_off = t.head_off;
        v.frac_q = t.frac_q;
        v.last_move_q = t.last_move_q;
        v.speed_q = t.speed_q;
        v.odometer_mm = t.odometer_mm;
        v.length_mm = t.spec.length_mm;
        snap->trains.push_back(std::move(v));
    }

    std::lock_guard<std::mutex> lock(out_mutex_);
    snapshot_ = std::move(snap);
    map_snapshot_ = std::move(map_snap);
    if (events_.size() > kMaxPendingEvents) events_.clear(); // nobody is listening
    events_.insert(events_.end(), world_.events.begin(), world_.events.end());
    world_.events.clear();
}

} // namespace wb
