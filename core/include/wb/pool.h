// Entity pool with stable ids. An id is a slot index (low 24 bits) plus a
// generation (high 8 bits), so a stale id never resolves to a newer entity in
// the same slot. Allocation always takes the lowest free slot and iteration is
// in slot order: both are deterministic and independent of memory addresses.
#pragma once

#include <memory>
#include <utility>
#include <vector>

#include "wb/serial.h"
#include "wb/types.h"

namespace wb {

constexpr u32 kPoolIndexBits = 24;
constexpr u32 kPoolIndexMask = (1u << kPoolIndexBits) - 1u;

constexpr u32 pool_index(u32 id) { return id & kPoolIndexMask; }
constexpr u32 pool_generation(u32 id) { return id >> kPoolIndexBits; }
constexpr u32 pool_make_id(u32 index, u32 generation) {
    return (generation << kPoolIndexBits) | index;
}

template <class T>
class Pool {
public:
    u32 create(T value) {
        u32 i = free_hint_;
        while (i < slots_.size() && slots_[i].alive) ++i;
        if (i == slots_.size()) slots_.emplace_back();
        Slot& s = slots_[i];
        s.alive = true;
        s.value = std::move(value);
        free_hint_ = i + 1;
        ++live_;
        return pool_make_id(i, s.generation);
    }

    bool destroy(u32 id) {
        const u32 i = pool_index(id);
        if (!valid(id)) return false;
        Slot& s = slots_[i];
        s.alive = false;
        s.generation = static_cast<u8>(s.generation + 1);
        s.value = T();
        if (i < free_hint_) free_hint_ = i;
        --live_;
        return true;
    }

    // Undo support. restore() puts back an entity destroyed since, under the id it had;
    // retract() removes one as if it had never been created (its id will be given out again:
    // only for entities nothing else refers to). Both leave the pool exactly as it was before
    // the destroy or the create they reverse.
    bool restore(u32 old_id, T value) {
        const u32 i = pool_index(old_id);
        if (i >= slots_.size() || slots_[i].alive || slots_[i].generation != static_cast<u8>(pool_generation(old_id) + 1u)) return false;
        Slot& s = slots_[i];
        s.alive = true;
        s.generation = static_cast<u8>(pool_generation(old_id));
        s.value = std::move(value);
        ++live_;
        return true;
    }
    bool retract(u32 id) {
        const u32 i = pool_index(id);
        if (!valid(id)) return false;
        slots_[i].alive = false;
        slots_[i].value = T();
        --live_;
        if (i < free_hint_) free_hint_ = i;
        if (i + 1 == slots_.size() && slots_[i].generation == 0) slots_.pop_back(); // the slot did not exist before
        if (free_hint_ > slots_.size()) free_hint_ = static_cast<u32>(slots_.size());
        return true;
    }

    bool valid(u32 id) const {
        const u32 i = pool_index(id);
        return i < slots_.size() && slots_[i].alive && slots_[i].generation == pool_generation(id);
    }

    T* get(u32 id) { return valid(id) ? &slots_[pool_index(id)].value : nullptr; }
    const T* get(u32 id) const { return valid(id) ? &slots_[pool_index(id)].value : nullptr; }

    // Slot access for ordered iteration: for (u32 i = 0; i < p.slot_count(); ++i) if (p.alive_at(i)) ...
    u32 slot_count() const { return static_cast<u32>(slots_.size()); }
    bool alive_at(u32 index) const { return index < slots_.size() && slots_[index].alive; }
    T& at(u32 index) { return slots_[index].value; }
    const T& at(u32 index) const { return slots_[index].value; }
    u32 id_at(u32 index) const { return pool_make_id(index, slots_[index].generation); }
    u32 live_count() const { return live_; }

    void clear() {
        slots_.clear();
        free_hint_ = 0;
        live_ = 0;
    }

    // save_item(Writer&, const T&) / load_item(Reader&, T&) are supplied by the caller.
    template <class SaveItem>
    void save(Writer& w, SaveItem save_item) const {
        w.put_u32(static_cast<u32>(slots_.size()));
        for (const Slot& s : slots_) {
            w.put_u8(s.generation);
            w.put_bool(s.alive);
            if (s.alive) save_item(w, s.value);
        }
    }

    template <class LoadItem>
    void load(Reader& r, LoadItem load_item) {
        clear();
        const u32 n = r.get_count(2);
        slots_.resize(n);
        free_hint_ = n;
        for (u32 i = 0; i < n && r.ok(); ++i) {
            Slot& s = slots_[i];
            s.generation = r.get_u8();
            s.alive = r.get_bool();
            if (s.alive) {
                load_item(r, s.value);
                ++live_;
            } else if (free_hint_ == n) {
                free_hint_ = i;
            }
        }
    }

private:
    struct Slot {
        T value{};
        u8 generation = 0;
        bool alive = false;
    };
    std::vector<Slot> slots_;
    u32 free_hint_ = 0; // no free slot below this index
    u32 live_ = 0;
};


// The same pool, its slots kept in chunks of 1,024 that copies of the pool share until one of them
// writes (as Map shares its tile chunks: docs/core/api.md 12.1, 21.5). For the map's objects: a
// snapshot of a 4,096-tile map with half a million objects copies a pointer a chunk, not the
// objects. A writing access (create, destroy, a non-const at() or get()) copies the chunk first
// when a copy still shares it; read through a const pool where nothing is written.
template <class T>
class CowPool {
public:
    u32 create(T value) {
        u32 i = free_hint_;
        while (i < n_ && cslot(i).alive) ++i;
        if (i == n_) grow();
        Slot& s = wslot(i);
        s.alive = true;
        s.value = std::move(value);
        free_hint_ = i + 1;
        ++live_;
        return pool_make_id(i, s.generation);
    }
    bool destroy(u32 id) {
        const u32 i = pool_index(id);
        if (!valid(id)) return false;
        Slot& s = wslot(i);
        s.alive = false;
        s.generation = static_cast<u8>(s.generation + 1);
        s.value = T();
        if (i < free_hint_) free_hint_ = i;
        --live_;
        return true;
    }
    bool restore(u32 old_id, T value) {
        const u32 i = pool_index(old_id);
        if (i >= n_ || cslot(i).alive || cslot(i).generation != static_cast<u8>(pool_generation(old_id) + 1u)) return false;
        Slot& s = wslot(i);
        s.alive = true;
        s.generation = static_cast<u8>(pool_generation(old_id));
        s.value = std::move(value);
        ++live_;
        return true;
    }
    bool retract(u32 id) {
        const u32 i = pool_index(id);
        if (!valid(id)) return false;
        Slot& s = wslot(i);
        s.alive = false;
        s.value = T();
        --live_;
        if (i < free_hint_) free_hint_ = i;
        if (i + 1 == n_ && s.generation == 0) shrink(); // the slot did not exist before
        if (free_hint_ > n_) free_hint_ = n_;
        return true;
    }
    bool valid(u32 id) const {
        const u32 i = pool_index(id);
        return i < n_ && cslot(i).alive && cslot(i).generation == pool_generation(id);
    }
    T* get(u32 id) { return valid(id) ? &wslot(pool_index(id)).value : nullptr; }
    const T* get(u32 id) const { return valid(id) ? &cslot(pool_index(id)).value : nullptr; }
    u32 slot_count() const { return n_; }
    bool alive_at(u32 index) const { return index < n_ && cslot(index).alive; }
    T& at(u32 index) { return wslot(index).value; }
    const T& at(u32 index) const { return cslot(index).value; }
    u32 id_at(u32 index) const { return pool_make_id(index, cslot(index).generation); }
    u32 live_count() const { return live_; }
    void clear() {
        chunks_.clear();
        n_ = 0;
        free_hint_ = 0;
        live_ = 0;
    }
    template <class SaveItem>
    void save(Writer& w, SaveItem save_item) const {
        w.put_u32(n_);
        for (u32 i = 0; i < n_; ++i) {
            const Slot& s = cslot(i);
            w.put_u8(s.generation);
            w.put_bool(s.alive);
            if (s.alive) save_item(w, s.value);
        }
    }
    template <class LoadItem>
    void load(Reader& r, LoadItem load_item) {
        clear();
        const u32 n = r.get_count(2);
        for (u32 i = 0; i < n; ++i) grow();
        free_hint_ = n;
        for (u32 i = 0; i < n && r.ok(); ++i) {
            Slot& s = wslot(i);
            s.generation = r.get_u8();
            s.alive = r.get_bool();
            if (s.alive) {
                load_item(r, s.value);
                ++live_;
            } else if (free_hint_ == n) {
                free_hint_ = i;
            }
        }
    }
    // Chunk identity, for copies that want to know what changed (a shared chunk is unchanged).
    static constexpr u32 kChunkShift = 10;
    u32 chunk_count() const { return static_cast<u32>(chunks_.size()); }
    bool chunk_unchanged(const CowPool& older, u32 c) const { return c < chunks_.size() && c < older.chunks_.size() && chunks_[c] == older.chunks_[c]; }

private:
    struct Slot {
        T value{};
        u8 generation = 0;
        bool alive = false;
    };
    struct Chunk {
        Slot s[1u << kChunkShift];
    };
    const Slot& cslot(u32 i) const { return chunks_[i >> kChunkShift]->s[i & ((1u << kChunkShift) - 1u)]; }
    Slot& wslot(u32 i) {
        std::shared_ptr<Chunk>& p = chunks_[i >> kChunkShift];
        if (p.use_count() > 1) p = std::make_shared<Chunk>(*p);
        return p->s[i & ((1u << kChunkShift) - 1u)];
    }
    void grow() {
        if ((n_ >> kChunkShift) >= chunks_.size()) chunks_.push_back(std::make_shared<Chunk>());
        ++n_;
    }
    void shrink() { // the last slot goes (as a vector's pop_back): reset it, drop an emptied chunk
        --n_;
        wslot(n_) = Slot();
        if ((n_ & ((1u << kChunkShift) - 1u)) == 0) chunks_.pop_back();
    }
    std::vector<std::shared_ptr<Chunk>> chunks_;
    u32 n_ = 0;
    u32 free_hint_ = 0;
    u32 live_ = 0;
};

} // namespace wb
