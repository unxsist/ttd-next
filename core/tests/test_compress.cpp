// Compressed saves (wb/compress.h): every kind of input comes back byte for byte, the same input
// always gives the same bytes, and damage is refused.
#include <string>
#include <vector>

#include "test_util.h"
#include "wb/compress.h"

using namespace wb;

namespace {
bool round_trip(const std::vector<u8>& raw, std::size_t* packed = nullptr) {
    std::vector<u8> a;
    std::vector<u8> b;
    compress(raw.data(), raw.size(), a);
    compress(raw.data(), raw.size(), b);
    std::vector<u8> back;
    std::string err;
    if (packed != nullptr) *packed = a.size();
    return a == b && decompress(a.data(), a.size(), back, &err) && back == raw;
}
} // namespace

WB_TEST(compression_round_trips_any_bytes) {
    WB_EXPECT(round_trip({}));
    WB_EXPECT(round_trip({7}));
    WB_EXPECT(round_trip({1, 2, 3, 4, 1, 2, 3, 4, 1, 2, 3, 4, 1}));
    std::vector<u8> zeros(1 << 20, 0);
    std::size_t packed = 0;
    WB_EXPECT(round_trip(zeros, &packed));
    WB_EXPECT(packed < 64); // a megabyte of nothing is a few bytes
    Rng rng;
    rng.seed(5);
    std::vector<u8> noise(100000);
    for (u8& b : noise) b = static_cast<u8>(rng.next_u32());
    WB_EXPECT(round_trip(noise, &packed));
    WB_EXPECT(packed < noise.size() + noise.size() / 64 + 32); // random bytes barely grow
    std::vector<u8> mixed;
    for (int i = 0; i < 200000; ++i) mixed.push_back(static_cast<u8>(i % 26 < 20 ? 0 : rng.below(4))); // like tiles
    WB_EXPECT(round_trip(mixed, &packed));
    WB_EXPECT(packed < mixed.size() / 3);
}

WB_TEST(compression_refuses_damage) {
    std::vector<u8> raw;
    for (int i = 0; i < 5000; ++i) raw.push_back(static_cast<u8>(i * 31 % 251));
    std::vector<u8> packed;
    compress(raw.data(), raw.size(), packed);
    std::vector<u8> back;
    std::string err;
    for (std::size_t at : {std::size_t{5}, std::size_t{12}, std::size_t{20}, packed.size() / 2, packed.size() - 1}) {
        std::vector<u8> bad = packed;
        bad[at] = static_cast<u8>(bad[at] ^ 0x5A);
        WB_EXPECT(!decompress(bad.data(), bad.size(), back, &err));
    }
    std::vector<u8> cut(packed.begin(), packed.end() - 3);
    WB_EXPECT(!decompress(cut.data(), cut.size(), back, &err));
    WB_EXPECT(!decompress(raw.data(), raw.size(), back, &err)); // not compressed at all
}

WB_TEST(saves_are_compressed_and_old_saves_still_load) {
    const ContentPtr content = wbt::game_content();
    World w;
    w.init(content, 128, 128, 10, 3);
    for (int i = 0; i < 100; ++i) w.step();
    std::vector<u8> save;
    std::vector<u8> raw;
    w.save_snapshot(save);
    w.save_snapshot_raw(raw);
    std::printf("  a 128 x 128 world: %zu bytes, %zu compressed\n", raw.size(), save.size());
    WB_EXPECT(is_compressed(save.data(), save.size()) && save.size() * 5 < raw.size());
    for (const std::vector<u8>* bytes : {&save, &raw}) {
        World back;
        std::string err;
        WB_EXPECT(back.load_snapshot(bytes->data(), bytes->size(), content, &err));
        WB_EXPECT(back.hash() == w.hash());
    }
}
