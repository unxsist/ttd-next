// Canonical binary serialisation. Every value is written field by field in
// little-endian byte order, so the stream contains no padding and is the same
// on every platform. The same stream feeds snapshots and the state hash.
#pragma once

#include <string>
#include <vector>

#include "wb/hash.h"
#include "wb/types.h"

namespace wb {

class Writer {
public:
    explicit Writer(std::vector<u8>* out) : out_(out) {}
    explicit Writer(Hasher64* hasher) : hasher_(hasher) {}

    void put_bytes(const void* data, std::size_t n) {
        if (n == 0) return;
        if (hasher_ != nullptr) {
            hasher_->bytes(data, n);
        } else {
            const u8* p = static_cast<const u8*>(data);
            out_->insert(out_->end(), p, p + n);
        }
    }
    void put_u8(u8 v) { put_bytes(&v, 1); }
    void put_i8(i8 v) { put_u8(static_cast<u8>(v)); }
    void put_bool(bool v) { put_u8(v ? 1 : 0); }
    void put_u16(u16 v) {
        const u8 b[2] = {static_cast<u8>(v), static_cast<u8>(v >> 8)};
        put_bytes(b, 2);
    }
    void put_i16(i16 v) { put_u16(static_cast<u16>(v)); }
    void put_u32(u32 v) {
        const u8 b[4] = {static_cast<u8>(v), static_cast<u8>(v >> 8), static_cast<u8>(v >> 16),
                         static_cast<u8>(v >> 24)};
        put_bytes(b, 4);
    }
    void put_i32(i32 v) { put_u32(static_cast<u32>(v)); }
    void put_u64(u64 v) {
        put_u32(static_cast<u32>(v));
        put_u32(static_cast<u32>(v >> 32));
    }
    void put_i64(i64 v) { put_u64(static_cast<u64>(v)); }
    void put_str(const std::string& s) {
        put_u32(static_cast<u32>(s.size()));
        put_bytes(s.data(), s.size());
    }

private:
    std::vector<u8>* out_ = nullptr;
    Hasher64* hasher_ = nullptr;
};

// Bounds-checked reader. After any failed read ok() is false and every further
// read returns zero; check ok() once at the end.
class Reader {
public:
    Reader(const u8* data, std::size_t n) : p_(data), end_(data + n) {}

    bool ok() const { return ok_; }
    bool at_end() const { return p_ == end_; }
    std::size_t remaining() const { return static_cast<std::size_t>(end_ - p_); }
    void fail() { ok_ = false; }

    bool get_bytes(void* out, std::size_t n) {
        if (!ok_ || remaining() < n) {
            ok_ = false;
            return false;
        }
        u8* o = static_cast<u8*>(out);
        for (std::size_t i = 0; i < n; ++i) o[i] = p_[i];
        p_ += n;
        return true;
    }
    u8 get_u8() {
        u8 v = 0;
        get_bytes(&v, 1);
        return v;
    }
    i8 get_i8() { return static_cast<i8>(get_u8()); }
    bool get_bool() { return get_u8() != 0; }
    u16 get_u16() {
        u8 b[2] = {0, 0};
        get_bytes(b, 2);
        return static_cast<u16>(b[0] | (b[1] << 8));
    }
    i16 get_i16() { return static_cast<i16>(get_u16()); }
    u32 get_u32() {
        u8 b[4] = {0, 0, 0, 0};
        get_bytes(b, 4);
        return static_cast<u32>(b[0]) | (static_cast<u32>(b[1]) << 8) | (static_cast<u32>(b[2]) << 16) |
               (static_cast<u32>(b[3]) << 24);
    }
    i32 get_i32() { return static_cast<i32>(get_u32()); }
    u64 get_u64() {
        const u64 lo = get_u32();
        const u64 hi = get_u32();
        return lo | (hi << 32);
    }
    i64 get_i64() { return static_cast<i64>(get_u64()); }
    std::string get_str() {
        const u32 n = get_u32();
        std::string s;
        if (!ok_ || remaining() < n) {
            ok_ = false;
            return s;
        }
        s.assign(reinterpret_cast<const char*>(p_), n);
        p_ += n;
        return s;
    }
    // Reads an element count and rejects counts that cannot fit in what is left.
    u32 get_count(std::size_t min_bytes_per_item) {
        const u32 n = get_u32();
        if (!ok_) return 0;
        if (min_bytes_per_item != 0 && static_cast<u64>(n) * min_bytes_per_item > remaining()) {
            ok_ = false;
            return 0;
        }
        return n;
    }

private:
    const u8* p_;
    const u8* end_;
    bool ok_ = true;
};

} // namespace wb
