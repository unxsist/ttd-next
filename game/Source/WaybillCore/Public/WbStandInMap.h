// A stand-in for the simulation's map, used until core/ and content/maps/hollowbrook.wbmap
// exist. Plain C++: no engine types, integers for everything the simulation would own.
// It follows docs/m1-diorama.md by eye and is thrown away when the real map arrives.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Unreal's build tool defines WAYBILLCORE_API as DLLEXPORT or DLLIMPORT (editor builds put every
// module in its own DLL) but those two are engine macros, and this code includes no engine header.
#if !defined(WAYBILLCORE_API)
#define WAYBILLCORE_API
#elif defined(_MSC_VER) && !defined(DLLEXPORT)
#define DLLEXPORT __declspec(dllexport)
#define DLLIMPORT __declspec(dllimport)
#endif

namespace wbstandin
{
	/** Ground kinds: the same values as wb::Ground in core/include/wb/map.h. */
	enum class Ground : uint8_t
	{
		Grass = 0, Meadow = 1, Pasture = 2, FieldCereal = 3, FieldRapeseed = 4, FieldRoots = 5, FieldPloughed = 6,
		ForestFloor = 7, Rock = 8, Sand = 9, Water = 10, RoadCobble = 11, LaneDirt = 12, Paving = 13, Gravel = 14, Garden = 15,
		Count = 16
	};

	constexpr int8_t kNoWater = -128;

	struct Object
	{
		std::string id;         // asset id as in docs/art/asset-contract.md (or a made-up one until it exists)
		float x = 0, y = 0;     // map metres (x east, y north)
		float bearing = 180;    // compass direction the asset's front faces (180 = south = unrotated)
		float scale = 1;
		uint32_t seed = 0;      // for per-instance variation
		uint8_t w = 0, h = 0;   // footprint in tiles (0 = none: trees, hedges, props)
	};

	/** Shaped like wb::Map so the renderer's loader is the same for both. */
	struct Map
	{
		int w = 64, h = 64;                 // tiles
		std::vector<int8_t> corner;         // (w+1)*(h+1) corner heights, in levels of 1 m
		std::vector<uint8_t> ground;        // w*h Ground
		std::vector<uint8_t> ground_var;    // w*h: bits 0-1 row direction, 2-3 crop stage, 4-7 tone
		std::vector<int8_t> water_level;    // w*h: surface level of a water tile, or kNoWater
		std::vector<uint8_t> flat;          // w*h 1 = must be rendered exactly as the tile plane (buildings, track, streets)
		std::vector<Object> objects;

		// Scenery beyond the map edge (like wb::Backdrop): a coarse grid of heights and cover.
		int back_cell_m = 0, back_origin_x_m = 0, back_origin_y_m = 0, back_w = 0, back_h = 0;
		std::vector<int16_t> back_height_dm;
		std::vector<uint8_t> back_cover;

		int corner_at(int x, int y) const { return corner[size_t(y) * size_t(w + 1) + size_t(x)]; }
		size_t tile(int x, int y) const { return size_t(y) * size_t(w) + size_t(x); }
		bool is_water(int x, int y) const { return water_level[tile(x, y)] != kNoWater; }
	};

	WAYBILLCORE_API Map make_hollowbrook();
}
