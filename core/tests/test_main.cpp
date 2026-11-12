#include <cstring>

#include "test_util.h"

namespace wbt {

std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}
int g_failures = 0;
int g_failures_in_test = 0;
const char* g_current = "";

std::string data_path(const char* name) { return std::string(WB_TEST_DATA_DIR) + "/" + name; }
std::string content_path(const char* name) { return std::string(WB_CONTENT_DIR) + "/" + name; }

ContentPtr test_content() {
    static ContentPtr content;
    if (content == nullptr) {
        std::string err;
        content = load_content_dir(data_path("data").c_str(), &err);
        if (content == nullptr) std::printf("cannot load test content: %s\n", err.c_str());
    }
    return content;
}

ContentPtr game_content() {
    static ContentPtr content;
    if (content == nullptr) {
        std::string err;
        content = load_content_dir(WB_CONTENT_DIR, &err);
        if (content == nullptr) std::printf("cannot load game content: %s\n", err.c_str());
    }
    return content;
}

CmdResult must(World& w, const Command& c, const char* file, int line) {
    const CmdResult r = w.execute(c);
    if (!r.ok()) {
        char buf[200];
        std::snprintf(buf, sizeof(buf), "command %s failed: %s (at %d,%d)", cmd_name(c.type), err_text(r.err), r.x, r.y);
        report_failure(file, line, buf);
    }
    return r;
}

bool lay(World& w, Turtle& t, int n, std::vector<TurtleStep>* steps) {
    for (int i = 0; i < n; ++i) {
        TurtleStep s;
        if (!t.advance(s)) return false;
        const CmdResult r = w.execute(cmd::build_track(s.x, s.y, piece_bit(s.piece)));
        if (!r.ok() && r.err != Err::AlreadyBuilt) return false;
        if (steps != nullptr) steps->push_back(s);
    }
    return true;
}

bool build_loop(World& w, i32 x, i32 y, int n1, int n2, int c) {
    Turtle t = Turtle::at(x, y, kEdgeW, 2);
    const int sides[4] = {n1, n2, n1, n2};
    for (int side = 0; side < 4; ++side) {
        if (!lay(w, t, sides[side])) return false;
        t.turn_left();
        if (!lay(w, t, c)) return false;
        t.turn_left();
    }
    return true;
}

LoopScenario make_loop_world(World& w, ContentPtr content, u64 seed) {
    LoopScenario sc;
    w.init(content, 48, 48, 4, seed);
    // Loop: 24 tiles east along row 6 from x = 10, corners of 5 diagonals, 20 tiles north.
    if (!build_loop(w, 10, 6, 24, 20, 5)) report_failure(__FILE__, __LINE__, "build_loop failed");
    sc.station = WB_MUST(w, cmd::build_station(15, 6, kAxisEW, 14, kTilePlatformA)).id;
    sc.line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(sc.line, sc.station, 1, 20 * kTicksPerSecond));
    sc.train = WB_MUST(w, cmd::create_train(sc.line)).id;
    const char* consist[] = {"loco_express_a", "tender_express_a", "coach_bogie_a", "coach_bogie_a", "coach_bogie_a", "coach_bogie_a", "coach_brake_a"};
    for (const char* v : consist) WB_MUST(w, cmd::train_add_vehicle(sc.train, content->find_vehicle(v)));
    // 112 m of platform, 99.4 m of train: centred, the head stands 1.7 m into tile 28.
    WB_MUST(w, cmd::place_train(sc.train, 28, 6, kLayerSurface, kPieceEW, 0, 1700));
    return sc;
}

u32 add_goods_train(World& w) {
    // A passing loop on row 7, joined to the main line on row 6 by two
    // diagonals at each end: it leaves in tile 13 and rejoins in tile 29.
    Turtle t = Turtle::at(12, 6, kEdgeW, 2);
    bool laid = lay(w, t, 1); // tile (12, 6), already there
    t.turn_left();
    laid = laid && lay(w, t, 2); // up to row 7
    t.turn_right();
    laid = laid && lay(w, t, 15); // row 7, tiles 14..28
    t.turn_right();
    laid = laid && lay(w, t, 2); // back down to row 6
    if (!laid) report_failure(__FILE__, __LINE__, "passing loop failed");
    const u32 station = w.stations.id_at(0);
    WB_MUST(w, cmd::build_station(16, 7, kAxisEW, 11, kTilePlatformB, station));
    const u32 line = WB_MUST(w, cmd::create_line()).id;
    WB_MUST(w, cmd::line_add_stop(line, station, 2, 30 * kTicksPerSecond));
    const u32 train = WB_MUST(w, cmd::create_train(line)).id;
    const char* consist[] = {"loco_tank_a", "wagon_coal_a", "wagon_coal_a", "wagon_coal_a", "wagon_van_a", "wagon_brake_a"};
    for (const char* v : consist) WB_MUST(w, cmd::train_add_vehicle(train, w.content->find_vehicle(v)));
    WB_MUST(w, cmd::place_train(train, 24, 7, kLayerSurface, kPieceEW, 0, 4000));
    return train;
}

} // namespace wbt

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "--write-golden") == 0) return wbt::write_golden_replay() ? 0 : 1;
    if (argc > 1 && std::strcmp(argv[1], "--bless-golden") == 0) return wbt::bless_golden_replay() ? 0 : 1;
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0;
    for (const wbt::TestCase& tc : wbt::registry()) {
        if (filter != nullptr && std::strstr(tc.name, filter) == nullptr) continue;
        wbt::g_current = tc.name;
        wbt::g_failures_in_test = 0;
        const int before = wbt::g_failures;
        tc.fn();
        ++run;
        std::printf("%s %s\n", wbt::g_failures == before ? "ok  " : "FAIL", tc.name);
    }
    std::printf("%d tests, %d failures\n", run, wbt::g_failures);
    return wbt::g_failures == 0 ? 0 : 1;
}
