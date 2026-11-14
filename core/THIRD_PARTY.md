# Third-party code in the simulation core and its tools

The simulation library (`core/include`, `core/src`) has **no third-party dependencies**: only the
C++20 standard library. Nothing here is GPL, and nothing was taken from OpenTTD.

| What | Where | Licence | Used by |
|---|---|---|---|
| stb_image_write 1.18 (Sean Barrett) | `tools/simview/third_party/stb_image_write.h` | Public domain (Unlicense) or MIT, at the user's choice | The debug viewer only, to write PNG files. Not part of the game. |

Algorithms implemented here from their published descriptions (no code copied):

- **xoshiro256\*\*** and **splitmix64** (David Blackman, Sebastiano Vigna; public domain): the
  simulation's random number generator, `core/include/wb/rng.h`.
- **LZ77** (Ziv and Lempel, 1977) with a hash chain of earlier positions: save compression,
  `core/src/compress.cpp`.
- **Monotone cubic interpolation** after Fritsch and Carlson (1980): the smooth terrain,
  `core/src/present_terrain.cpp`.

The test framework (`core/tests/test_util.h`) and the state hash (`core/include/wb/hash.h`) are
our own.
