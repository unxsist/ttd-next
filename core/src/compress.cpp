// Save compression (wb/compress.h): greedy LZ77 over a hash of the next four bytes, with a short
// chain of earlier candidates. Written for this project from the textbook description of LZ77.
#include "wb/compress.h"

#include <algorithm>
#include <cstring>

#include "wb/hash.h"
#include "wb/text.h"

namespace wb {

namespace compress_impl {

constexpr int kHashBits = 17;
constexpr u32 kNone = 0xFFFFFFFFu;
constexpr u32 kWindow = 1u << 22; // matches reach back 4 MiB
constexpr int kChain = 8;         // candidates looked at for each position
constexpr u32 kMinMatch = 4;

inline u32 read32(const u8* p) { return static_cast<u32>(p[0]) | static_cast<u32>(p[1]) << 8 | static_cast<u32>(p[2]) << 16 | static_cast<u32>(p[3]) << 24; }
inline u32 hash4(const u8* p) { return (read32(p) * 2654435761u) >> (32 - kHashBits); }

void put_varint(std::vector<u8>& out, u64 v) {
    while (v >= 0x80) {
        out.push_back(static_cast<u8>(v | 0x80));
        v >>= 7;
    }
    out.push_back(static_cast<u8>(v));
}

bool get_varint(const u8*& p, const u8* end, u64& v) {
    v = 0;
    for (int shift = 0; shift < 64; shift += 7) {
        if (p >= end) return false;
        const u8 b = *p++;
        v |= static_cast<u64>(b & 0x7F) << shift;
        if ((b & 0x80) == 0) return true;
    }
    return false;
}

void put_u32(std::vector<u8>& out, u32 v) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<u8>(v >> (8 * i)));
}
void put_u64(std::vector<u8>& out, u64 v) {
    for (int i = 0; i < 8; ++i) out.push_back(static_cast<u8>(v >> (8 * i)));
}

} // namespace compress_impl

bool is_compressed(const u8* data, std::size_t n) { return n >= 16 && compress_impl::read32(data) == kCompressedMagic; }

void compress(const u8* data, std::size_t n, std::vector<u8>& out) {
    using namespace compress_impl;
    out.clear();
    out.reserve(n / 3 + 64);
    put_u32(out, kCompressedMagic);
    put_u32(out, static_cast<u32>(n));
    put_u64(out, hash_bytes(data, n, kCompressedMagic));
    std::vector<u32> head(std::size_t{1} << kHashBits, kNone);
    // The previous position with the same hash, for the positions within the window (a ring: a
    // slot is only reused by a position a whole window later, when the old one is out of reach).
    std::vector<u32> prev(std::min<std::size_t>(n, kWindow), kNone);
    const std::size_t ring = prev.size();
    std::size_t lit = 0;             // where the pending literals begin
    std::size_t i = 0;
    const auto insert = [&](std::size_t at) {
        if (at + kMinMatch > n) return;
        const u32 h = hash4(data + at);
        prev[at % ring] = head[h];
        head[h] = static_cast<u32>(at);
    };
    while (i + kMinMatch <= n) {
        u32 best_len = 0;
        u32 best_off = 0;
        u32 cand = head[hash4(data + i)];
        for (int c = 0; c < kChain && cand != kNone && i - cand <= kWindow; ++c) {
            if (read32(data + cand) == read32(data + i)) {
                u32 len = kMinMatch;
                const std::size_t most = n - i;
                while (len + 8 <= most) { // eight bytes at a time, then the rest one by one
                    u64 a = 0, b = 0;
                    std::memcpy(&a, data + cand + len, 8);
                    std::memcpy(&b, data + i + len, 8);
                    if (a != b) break;
                    len += 8;
                }
                while (len < most && data[cand + len] == data[i + len]) ++len;
                if (len > best_len) {
                    best_len = len;
                    best_off = static_cast<u32>(i - cand);
                }
            }
            cand = prev[cand % ring];
        }
        if (best_len < kMinMatch) {
            insert(i);
            ++i;
            continue;
        }
        put_varint(out, i - lit);
        out.insert(out.end(), data + lit, data + i);
        put_varint(out, best_len - 3);
        put_varint(out, best_off - 1);
        // The match's positions go into the chains; of a long one (a run of equal tiles) only its
        // first and last 16, which is all a later match can use well and keeps long runs fast.
        if (best_len <= 64) {
            for (std::size_t k = 0; k < best_len; ++k) insert(i + k);
        } else {
            for (std::size_t k = 0; k < 16; ++k) insert(i + k);
            for (std::size_t k = best_len - 16; k < best_len; ++k) insert(i + k);
        }
        i += best_len;
        lit = i;
    }
    put_varint(out, n - lit);
    out.insert(out.end(), data + lit, data + n);
    put_varint(out, 0); // the end
}

bool decompress(const u8* data, std::size_t n, std::vector<u8>& out, std::string* err) {
    using namespace compress_impl;
    out.clear();
    if (!is_compressed(data, n)) return text_error(err, 0, "not a compressed block");
    const u32 raw = read32(data + 4);
    u64 want = 0;
    for (int i = 0; i < 8; ++i) want |= static_cast<u64>(data[8 + i]) << (8 * i);
    const u8* p = data + 16;
    const u8* end = data + n;
    out.reserve(raw);
    for (;;) {
        u64 lits = 0;
        if (!get_varint(p, end, lits) || lits > static_cast<u64>(end - p) || out.size() + lits > raw) return text_error(err, 0, "compressed block is damaged");
        out.insert(out.end(), p, p + lits);
        p += lits;
        u64 len = 0;
        if (!get_varint(p, end, len)) return text_error(err, 0, "compressed block is damaged");
        if (len == 0) break;
        len += 3;
        u64 off = 0;
        if (!get_varint(p, end, off)) return text_error(err, 0, "compressed block is damaged");
        off += 1;
        if (off > out.size() || out.size() + len > raw) return text_error(err, 0, "compressed block is damaged");
        const std::size_t from = out.size() - static_cast<std::size_t>(off);
        if (off >= len) { // apart: one copy
            const std::size_t at = out.size();
            out.resize(at + static_cast<std::size_t>(len));
            std::memcpy(out.data() + at, out.data() + from, static_cast<std::size_t>(len));
        } else {
            for (u64 k = 0; k < len; ++k) out.push_back(out[from + static_cast<std::size_t>(k)]); // it overlaps itself: byte by byte
        }
    }
    if (p != end || out.size() != raw || hash_bytes(out.data(), out.size(), kCompressedMagic) != want) return text_error(err, 0, "compressed block is damaged");
    return true;
}

} // namespace wb
