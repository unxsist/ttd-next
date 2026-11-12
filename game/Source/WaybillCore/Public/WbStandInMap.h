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
	/** What the ground of a tile is. The renderer maps these to terrain materials. */
	enum class Ground : uint8_t
	{
		Grass = 0,      // flock grass, the default
		RoughGrass,     // darker, damp or shaded grass
		Meadow,         // flower meadow
		Pasture,        // short grazed turf
		Ploughed,       // bare ploughed field
		Cereal,         // wheat: green in spring, gold in summer, stubble in autumn
		Rapeseed,       // yellow in spring
		Cobbles,        // square and village streets
		Lane,           // dirt lane, cart track, yard
		Forest,         // woodland floor
		Garden,         // village gardens, orchard grass
		Count
	};

	struct Object
	{
		std::string id;         // asset id as in docs/art/asset-contract.md (or a made-up one until it exists)
		float x = 0, y = 0;     // map metres (x east, y north)
		float bearing = 0;      // degrees clockwise from north that the asset's front faces
		float scale = 1;
		uint32_t seed = 0;      // for per-instance variation
		uint8_t w = 1, h = 1;   // footprint in tiles (for marker boxes)
	};

	struct Map
	{
		int w = 64, h = 64;                 // tiles
		std::vector<int16_t> corner;        // (w+1)*(h+1) corner heights, in levels of 1 m
		std::vector<uint8_t> ground;        // w*h Ground
		std::vector<uint8_t> field;         // w*h field id (0 = not a field): tint and row direction per field
		std::vector<uint8_t> water;         // w*h 1 = water tile
		std::vector<uint8_t> flat;          // w*h 1 = must be rendered exactly as the tile plane (buildings, track, streets)
		int water_level = 2;                // height level of the water tiles
		std::vector<Object> objects;

		int16_t corner_at(int x, int y) const { return corner[size_t(y) * size_t(w + 1) + size_t(x)]; }
		size_t tile(int x, int y) const { return size_t(y) * size_t(w) + size_t(x); }
	};

	WAYBILLCORE_API Map make_hollowbrook();
}
