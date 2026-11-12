// A very small test framework and the scenario builders the tests share.
#pragma once

#include <cstdio>
#include <string>
#include <vector>

#include "wb/command.h"
#include "wb/content.h"
#include "wb/mapfile.h"
#include "wb/replay.h"
#include "wb/text.h"
#include "wb/turtle.h"
#include "wb/world.h"

namespace wbt {

using namespace wb;

struct TestCase {
    const char* name;
    void (*fn)();
};
std::vector<TestCase>& registry();
extern int g_failures;
extern const char* g_current;

struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

extern int g_failures_in_test;

inline void report_failure(const char* file, int line, const char* what) {
    ++g_failures;
    if (++g_failures_in_test <= 6) std::printf("  FAIL %s:%d  %s   [%s]\n", file, line, what, g_current);
    else if (g_failures_in_test == 7) std::printf("  ... more failures in this test not shown\n");
}

#define WB_TEST(name)                                         \
    static void name();                                       \
    static ::wbt::Registrar registrar_##name(#name, &name);   \
    static void name()

#define WB_EXPECT(cond)                                                   \
    do {                                                                  \
        if (!(cond)) ::wbt::report_failure(__FILE__, __LINE__, #cond);    \
    } while (0)

#define WB_EXPECT_EQ(a, b)                                                                                   \
    do {                                                                                                     \
        const long long wbt_a = static_cast<long long>(a);                                                   \
        const long long wbt_b = static_cast<long long>(b);                                                   \
        if (wbt_a != wbt_b) {                                                                                \
            char wbt_buf[256];                                                                               \
            std::snprintf(wbt_buf, sizeof(wbt_buf), "%s == %s  (%lld vs %lld)", #a, #b, wbt_a, wbt_b);        \
            ::wbt::report_failure(__FILE__, __LINE__, wbt_buf);                                              \
        }                                                                                                    \
    } while (0)

// Content: the frozen test copy (tests/data) or the real game content.
ContentPtr test_content();
ContentPtr game_content();
std::string data_path(const char* name);
std::string content_path(const char* name);

// Runs a command now and expects it to succeed.
CmdResult must(World& w, const Command& c, const char* file, int line);
#define WB_MUST(world, command) ::wbt::must((world), (command), __FILE__, __LINE__)

// Lays `n` pieces straight ahead of the turtle. Returns false if a command fails.
bool lay(World& w, Turtle& t, int n, std::vector<TurtleStep>* steps = nullptr);

// A closed loop with rounded corners on flat land, running counter-clockwise
// from the west edge of tile (x, y): n1 tiles east, a corner of c diagonal
// pieces (c must be odd), n2 tiles north, and so on round.
bool build_loop(World& w, i32 x, i32 y, int n1, int n2, int c);

struct LoopScenario {
    u32 station = kNoId;
    u32 line = kNoId;
    u32 train = kNoId;
};
// A 48 x 48 flat world with a loop, a 14-tile station on its south side, a
// line stopping there and the express standing at the platform.
LoopScenario make_loop_world(World& w, ContentPtr content, u64 seed);

// Adds a second platform track (a passing loop north of the first) and a
// goods train to make_loop_world's layout.
u32 add_goods_train(World& w);

// tests/golden/loop.wbreplay: write it afresh from the scripted game, or keep
// its commands and store the hashes the current build produces.
bool write_golden_replay();
bool bless_golden_replay();

} // namespace wbt
