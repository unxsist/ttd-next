// The core's own random generator and hashing.
#include "state.h"

namespace wb::detail {

uint64_t splitmix64(uint64_t& x) {
  uint64_t z = (x += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

uint64_t hash64(uint64_t v) {
  uint64_t x = v;
  return splitmix64(x);
}

void Rng::seed(uint64_t v) {
  uint64_t x = v;
  for (uint64_t& w : s) w = splitmix64(x);
  if ((s[0] | s[1] | s[2] | s[3]) == 0) s[0] = 1;
}

static inline uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

uint64_t Rng::next() {
  const uint64_t r = rotl(s[1] * 5, 7) * 9;
  const uint64_t t = s[1] << 17;
  s[2] ^= s[0];
  s[3] ^= s[1];
  s[1] ^= s[2];
  s[0] ^= s[3];
  s[2] ^= t;
  s[3] = rotl(s[3], 45);
  return r;
}

uint32_t Rng::below(uint32_t n) {
  if (n <= 1) return 0;
  // unbiased: reject the top sliver
  const uint64_t limit = (UINT64_MAX / n) * n;
  uint64_t v;
  do v = next();
  while (v >= limit);
  return uint32_t(v % n);
}

}  // namespace wb::detail
