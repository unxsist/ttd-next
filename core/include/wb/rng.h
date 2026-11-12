// The simulation's own random number generator. Never use std:: or C library
// randomness in game state. The algorithm is xoshiro256** (Blackman and Vigna,
// public domain), seeded through splitmix64, implemented here from the
// published recurrence.
#pragma once

#include "wb/types.h"

namespace wb {

struct Rng {
    u64 s[4] = {1, 2, 3, 4};

    static u64 splitmix(u64& x) {
        x += 0x9E3779B97F4A7C15ull;
        u64 z = x;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    void seed(u64 v) {
        u64 x = v;
        for (u64& w : s) w = splitmix(x);
    }

    u64 next() {
        const u64 result = rotl(s[1] * 5, 7) * 9;
        const u64 t = s[1] << 17;
        s[2] ^= s[0];
        s[3] ^= s[1];
        s[1] ^= s[2];
        s[0] ^= s[3];
        s[2] ^= t;
        s[3] = rotl(s[3], 45);
        return result;
    }

    u32 next_u32() { return static_cast<u32>(next() >> 32); }

    // Uniform in [0, n). n must be > 0. Uses the high bits; the tiny bias for
    // huge n is irrelevant for game purposes and identical everywhere.
    u32 below(u32 n) { return static_cast<u32>((static_cast<u64>(next_u32()) * n) >> 32); }

    // Uniform in [lo, hi] inclusive.
    i32 range(i32 lo, i32 hi) {
        return lo + static_cast<i32>(below(static_cast<u32>(hi - lo) + 1u));
    }

private:
    static u64 rotl(u64 x, int k) { return (x << k) | (x >> (64 - k)); }
};

// A stateless hash for "variant seeds": the same inputs always give the same value.
inline u32 hash3(u32 a, u32 b, u32 c) {
    u64 x = (static_cast<u64>(a) << 32) ^ (static_cast<u64>(b) << 16) ^ c;
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    x ^= x >> 31;
    return static_cast<u32>(x ^ (x >> 32));
}

} // namespace wb
