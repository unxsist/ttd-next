// Foundations: hashing, random numbers, serialisation, pools, text, calendar.
#include "test_util.h"

using namespace wb;

WB_TEST(hash_does_not_depend_on_chunking) {
    u8 data[1000];
    for (int i = 0; i < 1000; ++i) data[i] = static_cast<u8>(i * 7 + 3);
    const u64 whole = hash_bytes(data, sizeof(data));
    Hasher64 h;
    std::size_t pos = 0;
    std::size_t chunk = 1;
    while (pos < sizeof(data)) {
        const std::size_t n = min_of(chunk, sizeof(data) - pos);
        h.bytes(data + pos, n);
        pos += n;
        chunk = chunk * 3 + 1;
    }
    WB_EXPECT(h.finish() == whole);
    data[500] ^= 1;
    WB_EXPECT(hash_bytes(data, sizeof(data)) != whole);
    WB_EXPECT(hash_bytes(data, 999) != hash_bytes(data, 1000));
    // Pinned values: the hash function must never change by accident (replays depend on it).
    WB_EXPECT(hash_bytes("abc", 3) == 0x27d602c2205e41a7ull);
    WB_EXPECT(hash_bytes("", 0) == 0x4e17cf67001b3979ull);
}

WB_TEST(rng_is_stable) {
    Rng a;
    a.seed(12345);
    Rng b;
    b.seed(12345);
    for (int i = 0; i < 100; ++i) WB_EXPECT(a.next() == b.next());
    Rng c;
    c.seed(12346);
    WB_EXPECT(c.next() != b.next());
    // First outputs for seed 1: pinned so the generator cannot drift.
    Rng g;
    g.seed(1);
    WB_EXPECT(g.next() == 0xb3f2af6d0fc710c5ull);
    WB_EXPECT(g.next() == 0x853b559647364ceaull);
    WB_EXPECT(hash3(1, 2, 3) == 0xffa0efecu);
    for (int i = 0; i < 1000; ++i) {
        const i32 v = g.range(-5, 9);
        WB_EXPECT(v >= -5 && v <= 9);
        WB_EXPECT(g.below(7) < 7);
    }
}

WB_TEST(serial_round_trip) {
    std::vector<u8> buf;
    Writer w(&buf);
    w.put_u8(200);
    w.put_i8(-100);
    w.put_u16(60000);
    w.put_i16(-30000);
    w.put_u32(4000000000u);
    w.put_i32(-2000000000);
    w.put_u64(0x0123456789ABCDEFull);
    w.put_i64(-1234567890123456789ll);
    w.put_str("Hollowbrook");
    w.put_bool(true);
    WB_EXPECT_EQ(buf.size(), 1 + 1 + 2 + 2 + 4 + 4 + 8 + 8 + 4 + 11 + 1);
    WB_EXPECT_EQ(buf[2], 60000 & 0xFF); // little-endian, no padding
    Reader r(buf.data(), buf.size());
    WB_EXPECT_EQ(r.get_u8(), 200);
    WB_EXPECT_EQ(r.get_i8(), -100);
    WB_EXPECT_EQ(r.get_u16(), 60000);
    WB_EXPECT_EQ(r.get_i16(), -30000);
    WB_EXPECT(r.get_u32() == 4000000000u);
    WB_EXPECT_EQ(r.get_i32(), -2000000000);
    WB_EXPECT(r.get_u64() == 0x0123456789ABCDEFull);
    WB_EXPECT(r.get_i64() == -1234567890123456789ll);
    WB_EXPECT(r.get_str() == "Hollowbrook");
    WB_EXPECT(r.get_bool());
    WB_EXPECT(r.ok() && r.at_end());
    r.get_u8();
    WB_EXPECT(!r.ok());
    // A hostile length cannot make the reader allocate or run past the end.
    const u8 bad[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    Reader r2(bad, 4);
    WB_EXPECT(r2.get_str().empty());
    WB_EXPECT(!r2.ok());
}

WB_TEST(pool_ids_are_stable) {
    Pool<int> p;
    const u32 a = p.create(10);
    const u32 b = p.create(20);
    const u32 c = p.create(30);
    WB_EXPECT_EQ(pool_index(a), 0);
    WB_EXPECT_EQ(pool_index(c), 2);
    WB_EXPECT(p.destroy(b));
    WB_EXPECT(p.get(b) == nullptr);
    WB_EXPECT(!p.destroy(b));
    const u32 d = p.create(40); // takes the lowest free slot, with a new generation
    WB_EXPECT_EQ(pool_index(d), 1);
    WB_EXPECT(d != b);
    WB_EXPECT(p.get(b) == nullptr);
    WB_EXPECT_EQ(*p.get(d), 40);
    WB_EXPECT_EQ(*p.get(a), 10);
    WB_EXPECT_EQ(p.live_count(), 3);
    p.destroy(a);
    p.destroy(c);
    const u32 e = p.create(50);
    WB_EXPECT_EQ(pool_index(e), 0);
    // Save and load keep ids, generations and the allocation order.
    std::vector<u8> buf;
    Writer w(&buf);
    p.save(w, [](Writer& ww, const int& v) { ww.put_i32(v); });
    Pool<int> q;
    Reader r(buf.data(), buf.size());
    q.load(r, [](Reader& rr, int& v) { v = rr.get_i32(); });
    WB_EXPECT(r.ok());
    WB_EXPECT_EQ(*q.get(e), 50);
    WB_EXPECT(q.get(a) == nullptr);
    WB_EXPECT(p.create(60) == q.create(60));
}

WB_TEST(text_scanner) {
    const char* text = "# comment\n\nalpha 12 -7  \"two words\" tail # trailing\n  beta\r\n";
    TextScanner sc(text, std::char_traits<char>::length(text));
    TextLine ln;
    WB_EXPECT(sc.next(ln));
    WB_EXPECT_EQ(ln.line_no, 3);
    WB_EXPECT_EQ(ln.size(), 5);
    WB_EXPECT(ln.is("alpha"));
    WB_EXPECT(ln[3] == "two words");
    i32 v = 0;
    WB_EXPECT(parse_i32(ln[2], v) && v == -7);
    WB_EXPECT(!parse_i32("12x", v));
    WB_EXPECT(!parse_i32("", v));
    WB_EXPECT(!parse_i32("99999999999", v));
    WB_EXPECT(ln[9].empty());
    WB_EXPECT(sc.next(ln) && ln.is("beta"));
    WB_EXPECT(!sc.next(ln));
    std::string s;
    append_int(s, -9223372036854775807ll - 1);
    WB_EXPECT(s == "-9223372036854775808");
    s.clear();
    append_hex_u64(s, 0xABCull);
    WB_EXPECT(s == "0000000000000abc");
    u64 hv = 0;
    WB_EXPECT(parse_hex_u64(s, hv) && hv == 0xABCull);
}

WB_TEST(calendar_runs_separately_from_ticks) {
    World w;
    w.init(wbt::test_content(), 8, 8, 2, 1);
    WB_EXPECT_EQ(w.cal.den, 36000); // 20 minutes at 30 ticks per second
    WB_MUST(w, cmd::set_calendar_date(1905, 0));
    WB_EXPECT_EQ(w.cal.day_of_year(), 0);
    for (int i = 0; i < 36000; ++i) w.step();
    WB_EXPECT_EQ(w.cal.year, 1906);
    WB_EXPECT_EQ(w.cal.day_of_year(), 0);
    // Every day of the year can be set and read back, at any pace.
    for (int pace : {600, 36000, 123457}) {
        WB_MUST(w, cmd::set_calendar_pace(pace));
        for (int d = 0; d < kDaysPerYear; ++d) {
            WB_MUST(w, cmd::set_calendar_date(1910, d));
            WB_EXPECT_EQ(w.cal.day_of_year(), d);
        }
    }
    // Changing the pace keeps the date.
    WB_MUST(w, cmd::set_calendar_pace(36000));
    WB_MUST(w, cmd::set_calendar_date(1905, 200));
    WB_MUST(w, cmd::set_calendar_pace(72000));
    WB_EXPECT_EQ(w.cal.day_of_year(), 200);
    // Freezing stops the calendar but not the ticks.
    WB_MUST(w, cmd::set_calendar_pace(0));
    const u32 tick = w.tick;
    for (int i = 0; i < 1000; ++i) w.step();
    WB_EXPECT_EQ(w.cal.day_of_year(), 200);
    WB_EXPECT_EQ(w.tick, tick + 1000);
    // The season value starts at 0 on 1 March and rises through the year.
    WB_MUST(w, cmd::set_calendar_pace(36500));
    WB_MUST(w, cmd::set_calendar_date(1905, 59));
    WB_EXPECT(w.cal.season_q16() < 200);
    WB_MUST(w, cmd::set_calendar_date(1905, 151)); // 1 June
    WB_EXPECT(w.cal.season_q16() > 0x3F00 && w.cal.season_q16() < 0x4200);
    WB_MUST(w, cmd::set_calendar_date(1905, 58)); // 28 February: the end of winter
    WB_EXPECT(w.cal.season_q16() > 0xFE00);
    i32 month = 0;
    i32 day = 0;
    calendar_month_day(59, month, day);
    WB_EXPECT(month == 3 && day == 1);
    calendar_month_day(364, month, day);
    WB_EXPECT(month == 12 && day == 31);
}

// The map's chunks (docs/core/api.md 12.1): a copy shares them until one side writes; the copy
// never sees the other's changes, and chunk_unchanged says which chunks differ.
WB_TEST(map_copies_share_chunks_until_written) {
    Map m;
    m.reset(100, 70, 5); // not a whole number of chunks either way
    m.tile(40, 40).road = 0x123;
    m.set_corner(100, 70, 9);
    const Map before = m; // a snapshot
    WB_EXPECT_EQ(m.chunks_x(), 4);
    WB_EXPECT_EQ(m.chunks_y(), 3);
    for (i32 cy = 0; cy < m.chunks_y(); ++cy)
        for (i32 cx = 0; cx < m.chunks_x(); ++cx) WB_EXPECT(m.chunk_unchanged(before, cx, cy));
    const u64 copies = m.chunk_copies();
    // Reading through a const map copies nothing.
    const Map& cm = m;
    u32 roads = 0;
    for (i32 y = 0; y < cm.height(); ++y)
        for (i32 x = 0; x < cm.width(); ++x) roads += cm.tile(x, y).road != 0 ? 1u : 0u;
    WB_EXPECT_EQ(roads, 1u);
    WB_EXPECT_EQ(m.chunk_copies(), copies);
    // A write copies its chunk only; the snapshot keeps the old value.
    m.tile(70, 10).track = 1;
    m.set_corner(32, 64, 7); // a corner on the edge of four chunks: its own corner chunk changes
    WB_EXPECT_EQ(before.tile(70, 10).track, 0);
    WB_EXPECT_EQ(before.corner(32, 64), 5);
    WB_EXPECT_EQ(m.corner(32, 64), 7);
    WB_EXPECT(!m.chunk_unchanged(before, 2, 0));               // the tile's chunk
    WB_EXPECT(!m.chunk_unchanged(before, 1, 2));               // the corner's chunk (1, 2) ...
    WB_EXPECT(!m.chunk_unchanged(before, 0, 1) && !m.chunk_unchanged(before, 1, 1) && !m.chunk_unchanged(before, 0, 2)); // ... and the tiles it is a far corner of
    WB_EXPECT(m.chunk_unchanged(before, 3, 0) && m.chunk_unchanged(before, 3, 2));
    WB_EXPECT_EQ(m.chunk_copies(), copies + 2);
    // The same bytes in a save as a flat map would give, and the same after loading.
    std::vector<u8> a;
    Writer w(&a);
    m.save(w);
    Map back;
    Reader r(a.data(), a.size());
    WB_EXPECT(back.load(r));
    WB_EXPECT_EQ(back.tile(70, 10).track, 1);
    WB_EXPECT_EQ(back.tile(40, 40).road, 0x123);
    WB_EXPECT_EQ(back.corner(100, 70), 9);
    WB_EXPECT_EQ(back.corner(32, 64), 7);
}

// A train up on a guideway and a train on the track beneath it hold their pieces apart.
WB_TEST(guideway_and_track_below_are_held_apart) {
    Reservations r;
    r.reset(16);
    const PieceRef below = make_ref(5, kLayerSurface, kPieceEW, 0);
    const PieceRef above = make_ref(5, kLayerGuide, kPieceEW, 0);
    WB_EXPECT(r.try_reserve(below, 1));
    WB_EXPECT(r.can_reserve(above));
    WB_EXPECT_EQ(r.holder(above), kNoId);
    WB_EXPECT(r.try_reserve(above, 2));
    WB_EXPECT_EQ(r.holder(below), 1u);
    WB_EXPECT_EQ(r.holder(above), 2u);
    WB_EXPECT(!r.can_reserve(make_ref(5, kLayerGuide, kPieceNS, 0))); // the guideway's own pieces still exclude each other
    r.release(above, 2);
    WB_EXPECT_EQ(r.holder(above), kNoId);
    WB_EXPECT_EQ(r.holder(below), 1u);
}
