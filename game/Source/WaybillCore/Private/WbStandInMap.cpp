#include "WbStandInMap.h"

#include <algorithm>
#include <cmath>

namespace wbstandin
{
	namespace
	{
		uint32_t hash(uint32_t a, uint32_t b = 0x9E3779B9u, uint32_t c = 0x85EBCA6Bu)
		{
			uint32_t h = a * 0x27D4EB2Du ^ (b + 0x165667B1u + (a << 6) + (a >> 2));
			h ^= c + 0x9E3779B9u + (h << 6) + (h >> 2);
			h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
			return h;
		}

		float rnd(uint32_t a, uint32_t b = 0, uint32_t c = 0) { return float(hash(a, b, c) & 0xFFFFFF) / float(0x1000000); }

		/** Smooth value noise, period-free, 0..1. */
		float noise(float x, float y, uint32_t seed)
		{
			const float fx = std::floor(x), fy = std::floor(y);
			const int ix = int(fx), iy = int(fy);
			float tx = x - fx, ty = y - fy;
			tx = tx * tx * (3 - 2 * tx); ty = ty * ty * (3 - 2 * ty);
			const float a = rnd(uint32_t(ix), uint32_t(iy), seed), b = rnd(uint32_t(ix + 1), uint32_t(iy), seed);
			const float c = rnd(uint32_t(ix), uint32_t(iy + 1), seed), d = rnd(uint32_t(ix + 1), uint32_t(iy + 1), seed);
			return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * ty;
		}

		float fbm(float x, float y, uint32_t seed)
		{
			return 0.55f * noise(x, y, seed) + 0.30f * noise(x * 2.1f, y * 2.1f, seed + 7) + 0.15f * noise(x * 4.3f, y * 4.3f, seed + 13);
		}

		float smooth(float a, float b, float x)
		{
			const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
			return t * t * (3 - 2 * t);
		}

		float bump(float x, float y, float cx, float cy, float r)
		{
			const float d = std::sqrt((x - cx) * (x - cx) + (y - cy) * (y - cy)) / r;
			return d >= 1 ? 0 : (1 - d * d) * (1 - d * d);
		}

		/** The river's centre line in tiles: enters in the west, meanders east through the middle. */
		float river_y(float x) { return 32.5f + 2.6f * std::sin(x * 0.115f + 0.6f) - 1.3f * std::sin(x * 0.047f + 1.2f); }

		/** Distance (tiles) from the water body: negative inside. River plus the mill pond in the east. */
		float water_sd(float x, float y)
		{
			const float river = std::fabs(y - river_y(x)) - 1.05f;
			const float px = (x - 51.5f) / 6.2f, py = (y - river_y(51.5f) + 0.6f) / 4.3f;
			const float pond = (std::sqrt(px * px + py * py) - 1.0f) * 4.3f;
			return std::min(river, pond);
		}
	}

	Map make_hollowbrook()
	{
		Map m;
		const int W = m.w, H = m.h;
		m.corner.assign(size_t(W + 1) * size_t(H + 1), 0);
		m.ground.assign(size_t(W) * size_t(H), uint8_t(Ground::Grass));
		m.ground_var.assign(size_t(W) * size_t(H), 0);
		std::vector<uint8_t> field(size_t(W) * size_t(H), 0);   // field id per tile while generating
		m.water_level.assign(size_t(W) * size_t(H), kNoWater);
		const int water_level = 2;
		m.flat.assign(size_t(W) * size_t(H), 0);

		// --- Heights: a flat valley floor in the south, the river through the middle, land rising
		// to wooded hills in the north and north-west, a knoll for the mill in the west.
		auto height = [&](float x, float y) -> float
		{
			const float sd = water_sd(x, y);
			float h = 3.6f + 0.9f * (fbm(x * 0.09f, y * 0.09f, 11) - 0.5f);                 // valley floor
			const float north = smooth(1.0f, 30.0f, y - river_y(x));
			h += north * (5.0f + 6.5f * fbm(x * 0.055f, y * 0.055f, 3));                      // the northern slope
			h += 10.5f * bump(x, y, 11.0f, 57.0f, 21.0f);                                     // north-west hill
			h += 8.0f * bump(x, y, 42.0f, 64.0f, 20.0f);                                      // the northern ridge (the tunnel goes under it)
			h += 4.0f * bump(x, y, 63.0f, 52.0f, 14.0f);
			h += 6.5f * bump(x, y, 8.5f, 41.5f, 6.5f);                                        // the mill's knoll
			h += 1.6f * smooth(6.0f, 26.0f, river_y(x) - y) * fbm(x * 0.07f, y * 0.07f, 29); // a little roll in the south
			// The valley dips to the river: banks one level above the water.
			const float bank = smooth(0.0f, 4.5f, sd);
			h = float(water_level) + 1.0f + (h - float(water_level) - 1.0f) * bank;
			if (sd < 0.25f) { h = float(water_level); }
			return h;
		};
		// Flat ground where things will be built: the station along the south, the village north of it.
		auto flat_level = [&](float x, float y, float& out) -> float
		{
			float w = 0;
			const float station = smooth(1.5f, 0.0f, std::max(std::fabs(y - 7.5f) - 2.5f, std::fabs(x - 31.0f) - 17.0f));
			const float village = smooth(3.0f, 0.0f, std::max(std::fabs(y - 17.5f) - 6.5f, std::fabs(x - 32.0f) - 10.0f));
			w = std::max(station, village);
			out = 4.0f;
			return w;
		};
		for (int y = 0; y <= H; ++y)
		{
			for (int x = 0; x <= W; ++x)
			{
				float h = height(float(x), float(y));
				float level = 4;
				const float w = flat_level(float(x), float(y), level);
				h = h + (level - h) * w;
				m.corner[size_t(y) * size_t(W + 1) + size_t(x)] = int8_t(std::lround(h));
			}
		}

		// --- Water tiles, and their corners pinned to the water level.
		for (int y = 0; y < H; ++y)
		{
			for (int x = 0; x < W; ++x)
			{
				if (water_sd(x + 0.5f, y + 0.5f) < 0.0f)
				{
					m.water_level[m.tile(x, y)] = int8_t(water_level);
					m.ground[m.tile(x, y)] = uint8_t(Ground::Water);
					for (int dy = 0; dy <= 1; ++dy)
						for (int dx = 0; dx <= 1; ++dx)
							m.corner[size_t(y + dy) * size_t(W + 1) + size_t(x + dx)] = int8_t(water_level);
				}
			}
		}

		// --- Ground kinds.
		auto set = [&](int x, int y, Ground g) { if (x >= 0 && y >= 0 && x < W && y < H && !m.is_water(x, y)) { m.ground[m.tile(x, y)] = uint8_t(g); } };
		auto tile_h = [&](int x, int y) { return 0.25f * float(m.corner_at(x, y) + m.corner_at(x + 1, y) + m.corner_at(x, y + 1) + m.corner_at(x + 1, y + 1)); };
		for (int y = 0; y < H; ++y)
		{
			for (int x = 0; x < W; ++x)
			{
				const float cx = x + 0.5f, cy = y + 0.5f;
				const float sd = water_sd(cx, cy);
				const float n = fbm(cx * 0.13f, cy * 0.13f, 41);
				Ground g = Ground::Grass;
				const float wood = 0.55f * bump(cx, cy, 11.0f, 57.0f, 22.0f) + 0.55f * bump(cx, cy, 42.0f, 64.0f, 19.0f) + 0.45f * bump(cx, cy, 63.0f, 52.0f, 13.0f) + 0.5f * (n - 0.5f);
				if (wood > 0.36f && tile_h(x, y) > 10.5f) { g = Ground::ForestFloor; }
				else if (sd < 2.2f) { g = Ground::Meadow; }
				else if (cy < river_y(cx) && cx < 21.0f) { g = n > 0.52f ? Ground::Meadow : Ground::Pasture; }     // the south-west meadow, cows
								set(x, y, g);
			}
		}

		// The patchwork: fields north of the river (and a few in the south-east), split into small
		// rectangles, each its own crop and its own field id.
		uint8_t next_field = 1;
		struct Rect { int x0, y0, x1, y1; };
		std::vector<Rect> stack, fields;
		stack.push_back({ 14, 38, 50, 58 });
		stack.push_back({ 44, 12, 60, 25 });
		stack.push_back({ 2, 12, 14, 22 });
		while (!stack.empty())
		{
			const Rect r = stack.back(); stack.pop_back();
			const int rw = r.x1 - r.x0, rh = r.y1 - r.y0;
			const uint32_t s = hash(uint32_t(r.x0 * 131 + r.y0), uint32_t(r.x1 * 17 + r.y1));
			if ((rw > 7 || rh > 6) && rw * rh > 20)
			{
				if (rw >= rh) { const int c = r.x0 + 3 + int(s % uint32_t(std::max(rw - 5, 1))); stack.push_back({ r.x0, r.y0, c, r.y1 }); stack.push_back({ c, r.y0, r.x1, r.y1 }); }
				else { const int c = r.y0 + 3 + int(s % uint32_t(std::max(rh - 5, 1))); stack.push_back({ r.x0, r.y0, r.x1, c }); stack.push_back({ r.x0, c, r.x1, r.y1 }); }
			}
			else { fields.push_back(r); }
		}
		static const Ground crops[] = { Ground::FieldCereal, Ground::FieldPloughed, Ground::FieldRapeseed, Ground::FieldCereal, Ground::Pasture, Ground::FieldRoots, Ground::FieldCereal, Ground::Meadow };
		for (const Rect& r : fields)
		{
			const uint8_t id = next_field++;
			const Ground crop = crops[hash(id, 77) % 8];
			for (int y = r.y0; y < r.y1; ++y)
			{
				for (int x = r.x0; x < r.x1; ++x)
				{
					if (x < 0 || y < 0 || x >= W || y >= H || m.is_water(x, y)) { continue; }
					if (water_sd(x + 0.5f, y + 0.5f) < 1.6f || Ground(m.ground[m.tile(x, y)]) == Ground::ForestFloor) { continue; }
					m.ground[m.tile(x, y)] = uint8_t(crop);
					field[m.tile(x, y)] = id;
					// rows along the field's long side; a tone of its own
					m.ground_var[m.tile(x, y)] = uint8_t(((r.x1 - r.x0) >= (r.y1 - r.y0) ? 0 : 1) | ((hash(id, 78) & 15u) << 4));
				}
			}
		}

		// The village: a cobbled square and streets, gardens around; the station yard to the south.
		for (int y = 11; y <= 24; ++y)
			for (int x = 22; x <= 42; ++x) { set(x, y, Ground::Garden); m.flat[m.tile(x, y)] = 1; field[m.tile(x, y)] = 0; }
		for (int y = 15; y <= 19; ++y) for (int x = 29; x <= 34; ++x) { set(x, y, Ground::RoadCobble); }
		for (int x = 22; x <= 42; ++x) { set(x, 17, Ground::RoadCobble); }
		for (int y = 10; y <= 24; ++y) { set(31, y, Ground::RoadCobble); set(32, y, Ground::RoadCobble); }
		for (int y = 25; y <= 40; ++y) { if (!m.is_water(31, y)) { set(31, y, Ground::LaneDirt); field[m.tile(31, y)] = 0; } }   // lane north to the farms
		for (int x = 14; x <= 48; ++x) for (int y = 5; y <= 9; ++y) { set(x, y, y == 9 ? Ground::Paving : (y >= 6 ? Ground::Gravel : Ground::Grass)); m.flat[m.tile(x, y)] = 1; field[m.tile(x, y)] = 0; }
		for (int x = 43; x <= 63; ++x) { set(x, 10, Ground::LaneDirt); field[m.tile(x, 10)] = 0; }   // the poplar road east

		// --- Objects. Ids follow the asset contract; most do not exist yet and draw as marker boxes.
		auto pick = [](const char* base, uint32_t count, uint32_t seed) { return std::string(base) + char('a' + seed % count); };
		auto add = [&](const std::string& id, float x, float y, float bearing, float scale, uint32_t seed, int w = 0, int h = 0)
		{
			Object o; o.id = id; o.x = x; o.y = y; o.bearing = bearing; o.scale = scale; o.seed = seed; o.w = uint8_t(w); o.h = uint8_t(h);
			m.objects.push_back(o);
		};
		const float T = 8.0f;
		for (int y = 0; y < H; ++y)
		{
			for (int x = 0; x < W; ++x)
			{
				const Ground g = Ground(m.ground[m.tile(x, y)]);
				if (m.is_water(x, y)) { continue; }
				const uint32_t s = hash(uint32_t(x), uint32_t(y), 5);
				const float sd = water_sd(x + 0.5f, y + 0.5f);
				if (g == Ground::ForestFloor)
				{
					const int count = 2 + int(s % 2);
					for (int i = 0; i < count; ++i)
					{
						const bool conifer = tile_h(x, y) > 11.5f + 2.0f * rnd(s, uint32_t(i), 3);
						add(pick(conifer ? "tree_spruce_" : "tree_oak_", 3, hash(s, uint32_t(i), 9)), (x + rnd(s, uint32_t(i), 1)) * T, (y + rnd(s, uint32_t(i), 2)) * T,
							rnd(s, uint32_t(i), 4) * 360.0f, 0.8f + 0.45f * rnd(s, uint32_t(i), 6), hash(s, uint32_t(i)));
					}
				}
				else if (sd > 0.2f && sd < 1.5f && (s % 5) == 0)
				{
					add(pick("tree_willow_", 2, s >> 5), (x + 0.5f) * T, (y + 0.5f) * T, rnd(s, 1) * 360.0f, 0.85f + 0.3f * rnd(s, 2), s);
				}
				else if ((g == Ground::Grass || g == Ground::Meadow) && (s % 23) == 0 && !m.flat[m.tile(x, y)])
				{
					add(pick("tree_oak_", 3, s >> 7), (x + 0.3f + 0.4f * rnd(s, 1)) * T, (y + 0.3f + 0.4f * rnd(s, 2)) * T, rnd(s, 3) * 360.0f, 0.9f + 0.4f * rnd(s, 4), s);
				}
			}
		}
		// Hedges along field boundaries, with gaps; an orchard; poplars along the east road.
		for (int y = 1; y < H; ++y)
		{
			for (int x = 1; x < W; ++x)
			{
				const uint8_t f = field[m.tile(x, y)];
				if (f != field[m.tile(x - 1, y)] && (f || field[m.tile(x - 1, y)]) && hash(uint32_t(x), uint32_t(y), 91) % 7 != 0)
					add(pick("hedge_8m_", 2, hash(uint32_t(x), uint32_t(y), 95)), x * T, (y + 0.5f) * T, 180.0f, 1.0f, hash(uint32_t(x), uint32_t(y), 92));
				if (f != field[m.tile(x, y - 1)] && (f || field[m.tile(x, y - 1)]) && hash(uint32_t(x), uint32_t(y), 93) % 7 != 0)
					add(pick("hedge_8m_", 2, hash(uint32_t(x), uint32_t(y), 96)), (x + 0.5f) * T, y * T, 90.0f, 1.0f, hash(uint32_t(x), uint32_t(y), 94));
			}
		}
		for (int y = 26; y <= 29; ++y)
			for (int x = 36; x <= 42; ++x)
			{
				if (m.is_water(x, y) || water_sd(x + 0.5f, y + 0.5f) < 1.0f) { continue; }
				m.ground[m.tile(x, y)] = uint8_t(Ground::Garden);
				add(pick("tree_apple_", 2, hash(uint32_t(x), uint32_t(y), 11)), (x + 0.5f) * T, (y + 0.5f) * T, rnd(uint32_t(x), uint32_t(y), 8) * 360.0f, 0.9f + 0.2f * rnd(uint32_t(x), uint32_t(y), 9), hash(uint32_t(x), uint32_t(y), 10));
			}
		for (int x = 44; x <= 63; ++x) { add(pick("tree_poplar_", 2, hash(uint32_t(x), 14)), (x + 0.5f) * T, 11.15f * T, 0.0f, 0.9f + 0.25f * rnd(uint32_t(x), 12), hash(uint32_t(x), 13)); }

		// Buildings: marker footprints until the village kit exists.
		add("station_building_a", 31.0f * T, 9.0f * T + 4.0f, 180.0f, 1.0f, 1, 2, 1);
		add("church_a", 36.5f * T, 20.5f * T, 180.0f, 1.0f, 2, 2, 3);
		add("mill_tower_a", 8.5f * T, 41.5f * T, 135.0f, 1.0f, 3, 1, 1);
		m.flat[m.tile(8, 41)] = 1;
		add("barn_a", 29.5f * T, 42.5f * T, 90.0f, 1.0f, 4, 2, 1);
		add("barn_a", 52.5f * T, 21.5f * T, 0.0f, 1.0f, 5, 2, 1);
		static const char* houses[] = { "house_cottage_a", "house_cottage_b", "house_cottage_c", "house_terrace_a", "house_terrace_b", "house_timber_a", "house_villa_a", "house_corner_a" };
		for (int y = 12; y <= 23; y += 2)
		{
			for (int x = 23; x <= 41; x += 2)
			{
				if (Ground(m.ground[m.tile(x, y)]) != Ground::Garden) { continue; }
				const uint32_t s = hash(uint32_t(x), uint32_t(y), 55);
				if (s % 4 == 0 || (x >= 35 && x <= 38 && y >= 19 && y <= 22)) { continue; }
				add(houses[s % 8], (x + 0.5f) * T, (y + 0.5f) * T, float((s >> 8) % 4) * 90.0f, 1.0f, s, 1, 1);
			}
		}
		// --- Backdrop: rolling land out to about 2 km, hills rising toward the horizon, the river
		// valley running on to the west and the east.
		m.back_cell_m = 32;
		m.back_origin_x_m = -1792; m.back_origin_y_m = -1792;
		m.back_w = 4096 / 32 + 1; m.back_h = 4096 / 32 + 1;
		m.back_height_dm.assign(size_t(m.back_w) * size_t(m.back_h), 0);
		m.back_cover.assign(size_t(m.back_w) * size_t(m.back_h), uint8_t(Ground::Grass));
		for (int j = 0; j < m.back_h; ++j)
		{
			for (int i = 0; i < m.back_w; ++i)
			{
				const float xm = float(m.back_origin_x_m + i * m.back_cell_m), ym = float(m.back_origin_y_m + j * m.back_cell_m);
				const float tx = xm / T, ty = ym / T;                       // tiles
				const float cx = std::clamp(tx, 0.0f, float(W)), cy = std::clamp(ty, 0.0f, float(H));
				const float edge = height(cx, cy);                           // the land at the nearest map edge
				const float out = std::sqrt((tx - cx) * (tx - cx) + (ty - cy) * (ty - cy)) * T;   // metres beyond the edge
				const float far = smooth(0.0f, 900.0f, out);
				const float roll = 14.0f * (fbm(xm * 0.0021f, ym * 0.0021f, 71) - 0.45f) + 5.0f * (fbm(xm * 0.006f, ym * 0.006f, 73) - 0.5f);
				const float rim = 70.0f * smooth(700.0f, 1900.0f, out) * (0.55f + 0.9f * fbm(xm * 0.0012f, ym * 0.0012f, 79));
				// the valley: low along the river's line, which keeps to the map's middle latitude with slow bends
				const float valley_y = (river_y(std::clamp(tx, 0.0f, float(W))) + 9.0f * std::sin(tx * 0.021f)) * T;
				const float v = std::fabs(ym - valley_y);
				const float valley = smooth(40.0f, 420.0f, v);
				float h = edge + (roll + rim) * far;
				h = (float(water_level) + 1.2f) + (h - float(water_level) - 1.2f) * (0.25f + 0.75f * valley);
				h += 8.0f * far * smooth(0.0f, 600.0f, ty * T - 512.0f);     // the north stays higher
				const bool river = v < 26.0f && (tx < 0.0f || tx > float(W));
				if (river) { h = float(water_level) - 1.0f; }
				m.back_height_dm[size_t(j) * size_t(m.back_w) + size_t(i)] = int16_t(std::lround(h * 10.0f));
				uint8_t cover = uint8_t(Ground::Grass);
				const float n = fbm(xm * 0.004f, ym * 0.004f, 83);
				if (river) { cover = uint8_t(Ground::Water); }
				else if (n > 0.56f || rim * far > 28.0f) { cover = uint8_t(Ground::ForestFloor); }
				else
				{
					static const Ground far_crops[] = { Ground::FieldCereal, Ground::Pasture, Ground::FieldPloughed, Ground::Grass, Ground::FieldRapeseed, Ground::Meadow, Ground::FieldRoots, Ground::Grass };
					cover = uint8_t(far_crops[hash(uint32_t(int(std::floor(xm / 96.0f)) + 4096), uint32_t(int(std::floor(ym / 80.0f)) + 4096), 87) % 8]);
				}
				m.back_cover[size_t(j) * size_t(m.back_w) + size_t(i)] = cover;
			}
		}
		return m;
	}
}
