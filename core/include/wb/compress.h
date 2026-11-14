// Compression for saves (docs/core/api.md 12): our own LZ77, byte-exact and deterministic (the same
// input gives the same bytes on every machine), with the raw size and a hash of the raw bytes in
// its header so that a damaged save is refused instead of loaded wrong.
//
// Container: "WBZ1", u32 raw size, u64 hash of the raw bytes, then sequences of
//   varint literal count, the literals, varint (match length - 3) (0 = the end), varint offset - 1.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "wb/types.h"

namespace wb {

constexpr u32 kCompressedMagic = 0x315A4257u; // "WBZ1"

void compress(const u8* data, std::size_t n, std::vector<u8>& out);
// False (and why in `err`) when the bytes are not a whole, undamaged compressed block.
bool decompress(const u8* data, std::size_t n, std::vector<u8>& out, std::string* err);
// Whether the bytes start like a compressed block.
bool is_compressed(const u8* data, std::size_t n);

} // namespace wb
