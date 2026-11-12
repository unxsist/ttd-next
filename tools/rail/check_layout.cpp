// Devbox check of the rail test layouts (no Unreal): builds them through FWbRailSim, prints the
// track geometry and runs the express for a while. Build and run: tools/rail/check_layout.sh
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

#include "WbRailSim.h"

using namespace wb;

static std::string slurp(const std::string& path) {
    std::ifstream f(path);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

int main(int argc, char** argv) {
    const std::string content = argc > 1 ? argv[1] : "content";
    const bool stress = argc > 2 && std::strcmp(argv[2], "stress") == 0;
    const int seconds = argc > 3 ? std::atoi(argv[3]) : 200;
    FWbRailSim sim;
    std::string err;
    if (!sim.LoadContent(slurp(content + "/objects.wbreg"), slurp(content + "/vehicles.wbveh"), err)) {
        std::printf("content: %s\n", err.c_str());
        return 1;
    }
    // The same geometry the game reads from the art sidecars (art/export/rolling/*.json).
    {
        FWbRailVehiclePatch p;
        p.Id = "tender_express_a"; p.Asset = "tender_a"; p.LengthMm = 6900; p.GuideFrontMm = 1250; p.GuideRearMm = 5150;
        p.Axles = {{1250, 600, false}, {3200, 600, false}, {5150, 600, false}};
        sim.PatchVehicle(p);
        for (const char* id : {"coach_bogie_a", "coach_brake_a"}) {
            FWbRailVehiclePatch c;
            c.Id = id; c.Asset = std::strcmp(id, "coach_bogie_a") == 0 ? "coach_a" : "coach_brake_a";
            c.LengthMm = 13520; c.GuideFrontMm = 2560; c.GuideRearMm = 10960;
            BogieDef b; b.wheel_radius_mm = 525; b.axle_offsets_mm = {-1200, 1200};
            b.pivot_mm = 2560; c.Bogies.push_back(b);
            b.pivot_mm = 10960; c.Bogies.push_back(b);
            sim.PatchVehicle(c);
        }
    }
    sim.FinishContent();
    const bool ok = stress ? sim.BuildStressLayout(seconds > 0 ? 3000 : 3000, err) : sim.BuildTestLayout(argc > 4, err);
    if (!ok) {
        std::printf("layout failed: %s\n", err.c_str());
        return 1;
    }
    auto snap = sim.Snapshot();
    present::TrackGeometry geom;
    sim.BuildGeometry(snap->map->map, geom);
    double total = 0;
    std::size_t samples = 0;
    for (const auto& l : geom.lines) {
        total += l.samples.empty() ? 0 : l.samples.back().dist;
        samples += l.samples.size();
    }
    std::printf("map %dx%d  lines %zu (%.0f m, %zu samples)  junctions %zu  structures %zu  trains %zu\n", snap->map->map.width(), snap->map->map.height(),
                geom.lines.size(), total, samples, geom.junctions.size(), geom.structures.size(), snap->trains.size());
    if (!stress) {
        for (const auto& l : geom.lines) {
            float bank = 0;
            double zmin = 1e9, zmax = -1e9;
            for (const auto& s : l.samples) { bank = std::max(bank, std::fabs(s.bank)); zmin = std::min(zmin, s.pos.z); zmax = std::max(zmax, s.pos.z); }
            std::printf("  line %s closed=%d len %.1f m samples %zu  from (%.1f, %.1f) to (%.1f, %.1f)  z %.2f..%.2f  max bank %.1f deg\n", l.kind == present::LineKind::Trunk ? "trunk" : "conn ",
                        int(l.closed), l.samples.back().dist, l.samples.size(), l.samples.front().pos.x, l.samples.front().pos.y, l.samples.back().pos.x, l.samples.back().pos.y, zmin, zmax, bank * 57.3);
        }
        for (const auto& j : geom.junctions) {
            std::printf("  junction at (%.1f, %.1f) level %d:", j.pos.x, j.pos.y, j.level);
            for (const auto& b : j.branches) std::printf("  [line %u turn %d R %.1f]", b.line, int(b.turn), b.radius_m);
            std::printf("\n");
        }
        for (const auto& s : geom.structures)
            std::printf("  structure layer %d axis %d at (%d, %d) x%d level %d portals %.2f %.2f\n", s.layer, s.axis, s.x, s.y, s.tiles, s.level, s.portal_a_m, s.portal_b_m);
    }
    std::vector<Event> events;
    const u32 hero = sim.HeroTrain();
    for (int t = 0; t < seconds * 30; ++t) {
        sim.Step(1);
        if (stress) continue;
        sim.DrainEvents(events);
        for (const Event& e : events) std::printf("    t=%.2f event %d a=%u b=%u\n", e.tick / 30.0, int(e.type), e.a, e.b);
        events.clear();
        if (t % 60 == 59) {
            snap = sim.Snapshot();
            for (const auto& tv : snap->trains) {
                if (tv.id != hero) continue;
                present::TrainPose pose;
                sim.PoseTrain(snap->map->map, tv, 1.0, pose);
                const auto& b = pose.vehicles[0].body;
                std::printf("t=%5.1f state %d  loco (%.1f, %.1f, %.2f) fwd (%.2f, %.2f, %.2f) v=%.1f m/s rolled %.1f\n", (t + 1) / 30.0, int(tv.state), b.pos.x, b.pos.y, b.pos.z, b.forward.x,
                            b.forward.y, b.forward.z, pose.speed_m_s, pose.rolled_m);
            }
        }
    }
    if (stress) {
        snap = sim.Snapshot();
        int moving = 0;
        for (const auto& tv : snap->trains) moving += tv.speed_q != 0 ? 1 : 0;
        std::printf("stress: %zu trains, %d moving after %d s\n", snap->trains.size(), moving, seconds);
    }
    return 0;
}
