// wbhash64: the state hash. A small, fast, non-cryptographic 64-bit hash of a
// byte stream, written for this project. The result depends only on the bytes,
// not on how they are chunked, and is the same on every platform.
#pragma once

#include "wb/types.h"

namespace wb {

class Hasher64 {
public:
    explicit Hasher64(u64 seed = 0) : h_(seed ^ 0x9E3779B97F4A7C15ull) {}

    void bytes(const void* data, std::size_t n) {
        const u8* p = static_cast<const u8*>(data);
        len_ += n;
        while (n > 0) {
            buf_ |= static_cast<u64>(*p) << (8 * fill_);
            ++p;
            --n;
            if (++fill_ == 8) {
                word(buf_);
                buf_ = 0;
                fill_ = 0;
            }
        }
    }

    u64 finish() const {
        u64 h = h_;
        if (fill_ != 0) h = step(h, buf_);
        h ^= len_ * 0xC2B2AE3D27D4EB4Full;
        return mix(h);
    }

    static u64 mix(u64 x) {
        x ^= x >> 32;
        x *= 0xD6E8FEB86659FD93ull;
        x ^= x >> 32;
        x *= 0xD6E8FEB86659FD93ull;
        x ^= x >> 32;
        return x;
    }

private:
    static u64 rotl(u64 x, int r) { return (x << r) | (x >> (64 - r)); }
    static u64 step(u64 h, u64 w) {
        h ^= mix(w + 0x8CB92BA72F3D8DD7ull);
        return rotl(h, 29) * 0x9FB21C651E98DF25ull + 0x2545F4914F6CDD1Dull;
    }
    void word(u64 w) { h_ = step(h_, w); }

    u64 h_;
    u64 buf_ = 0;
    u64 len_ = 0;
    unsigned fill_ = 0;
};

inline u64 hash_bytes(const void* data, std::size_t n, u64 seed = 0) {
    Hasher64 h(seed);
    h.bytes(data, n);
    return h.finish();
}

} // namespace wb
