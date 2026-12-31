// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbrush.h"

#include "halfcliff.h"
#include "latgen.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rampcorners.h"
#include "rmgclifftile.h"
#include "rmgcoast.h"
#include "rmgramps.h"
#include "rmgslopes.h"
#include "rmgways.h"
#include "tiledigest.h"
#include "watershore.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <queue>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LandBrush {

namespace {

using LandPlan::SubShape;
using LandPlan::TileSet;
using LandPlan::TileShape;

// ---- Choice IDs (stable across theatres) ----
enum CliffChoiceId : int {
	CHOICE_CLIFF = 0,
	CHOICE_HALF_CLIFF = 1,
	CHOICE_WATER_CLIFF = 2,
	CHOICE_CRYSTAL_CLIFF = 3,
	CHOICE_RETAINING_WALL = 4,
	CHOICE_SLOPE_FIRST = 5,
};

constexpr int SIDE_DX[4] = {0, 1, 0, -1};		// NORTH, EAST, SOUTH, WEST
constexpr int SIDE_DY[4] = {-1, 0, 1, 0};

constexpr Side Opposite_Side(Side s) noexcept
{
	return static_cast<Side>((static_cast<int>(s) + 2) & 3);
}

constexpr std::uint8_t Side_Bit(Side s) noexcept
{
	return static_cast<std::uint8_t>(1u << static_cast<int>(s));
}

constexpr int FULL_BACK_DX[6] = {0, -1, 2, 1, -1, 1};		// cell.cpp:1476-1482
constexpr int FULL_BACK_DY[6] = {-1, 0, 2, 1, 1, -1};

// Exact IceSetLut from code/map.cpp:7536-7570 (index bits: N=128, NW=64, W=32, SW=16, S=8, SE=4, E=2, NE=1).
constexpr signed char ICE_SET_LUT[256] = {
	-1, 33, 2,  2,  34, 37, 2,  2,
	4,  26, 6,  6,  4,  26, 6,  6,
	35, 45, 17, 17, 38, 41, 17, 17,
	4,  26, 6,  6,  4,  26, 6,  6,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	32, 36, 25, 25, 44, 40, 25, 25,
	19, 30, 20, 20, 19, 30, 20, 20,
	39, 43, 29, 29, 42, 46, 29, 29,
	19, 30, 20, 20, 19, 30, 20, 20,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	1,  1,  3,  3,  16, 16, 3,  3,
	5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,
	5,  5,  7,  7,  5,  5,  7,  7,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	1,  1,  3,  3,  16, 16, 3,  3,
	5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,
	5,  5,  7,  7,  5,  5,  7,  7,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2
};

// Converts IceSetLut index (MG_FACINGF bit order) into Dir8.
constexpr std::uint8_t Ice_Index_To_Dir8(int idx) noexcept
{
	std::uint8_t m = 0;
	if (idx & 128) m |= DIR_N;
	if (idx & 1)   m |= DIR_NE;
	if (idx & 2)   m |= DIR_E;
	if (idx & 4)   m |= DIR_SE;
	if (idx & 8)   m |= DIR_S;
	if (idx & 16)  m |= DIR_SW;
	if (idx & 32)  m |= DIR_W;
	if (idx & 64)  m |= DIR_NW;
	return m;
}

constexpr int Popcount8(std::uint8_t v) noexcept
{
	int c = 0;
	while (v != 0) {
		v = static_cast<std::uint8_t>(v & (v - 1));
		++c;
	}
	return c;
}

// ---- TMP art inspection (ArtProbe + WaterShore::Art_Water) ----

struct ArtTileStats {
	bool Valid = false;
	std::uint32_t AllWaterMask = 0;
	std::uint32_t DrySubMask = 0;
	std::uint8_t WaterSides = 0;
	std::uint8_t LowWaterSides = 0;
};

ArtTileStats Probe_Tile_Art(ArtProbe const & art, int tile, TileShape const & shape, std::uint32_t low_mask)
{
	ArtTileStats out;
	if (!art.ReadTile || !art.HasPalette || !shape.Exists()) return out;

	std::vector<unsigned char> tmp;
	if (!art.ReadTile(tile, tmp)) return out;
	if (tmp.size() < TileDigest::OFFSETS) return out;

	unsigned int const tw = TileDigest::Word(tmp.data());
	unsigned int const th = TileDigest::Word(tmp.data() + 4);
	if (static_cast<int>(tw) != shape.Width || static_cast<int>(th) != shape.Height) return out;
	std::size_t const count = static_cast<std::size_t>(tw) * static_cast<std::size_t>(th);
	if (TileDigest::OFFSETS + count * 4 > tmp.size()) return out;

	bool is_water_pal[256] = {};
	for (int i = 1; i < 256; ++i) {
		float const r = art.PaletteRgb[static_cast<std::size_t>(i * 3 + 0)] / 255.0f;
		float const g = art.PaletteRgb[static_cast<std::size_t>(i * 3 + 1)] / 255.0f;
		float const b = art.PaletteRgb[static_cast<std::size_t>(i * 3 + 2)] / 255.0f;
		is_water_pal[i] = WaterShore::Art_Water(r, g, b, art.SnowTheatre) > 0.5f;
	}

	auto present_at = [&](int sx, int sy) -> bool {
		if (sx < 0 || sy < 0 || sx >= shape.Width || sy >= shape.Height) return false;
		return shape.Subs[static_cast<std::size_t>(sy * shape.Width + sx)].Present;
	};
	auto low_at = [&](int sx, int sy) -> bool {
		if (!present_at(sx, sy)) return false;
		int const sub = sy * shape.Width + sx;
		return sub < 32 && ((low_mask >> sub) & 1u) != 0;
	};

	int side_water[4] = {};
	int side_total[4] = {};
	int low_side_water[4] = {};
	int low_side_total[4] = {};

	for (int sy = 0; sy < shape.Height; ++sy) {
		for (int sx = 0; sx < shape.Width; ++sx) {
			int const sub = sy * shape.Width + sx;
			if (!shape.Subs[static_cast<std::size_t>(sub)].Present) continue;
			std::size_t const off = static_cast<std::size_t>(TileDigest::Word(tmp.data() + TileDigest::OFFSETS + static_cast<std::size_t>(sub) * 4));
			if (off == 0 || off + LatGen::RECORD_HEADER + LatGen::DIAMOND_BYTES > tmp.size()) continue;

			out.Valid = true;
			unsigned char const * px = tmp.data() + off + LatGen::RECORD_HEADER;
			int sub_water = 0;
			int sub_total = 0;
			bool const is_low = sub < 32 && ((low_mask >> sub) & 1u) != 0;

			bool const outer[4] = {
				!present_at(sx, sy - 1),
				!present_at(sx + 1, sy),
				!present_at(sx, sy + 1),
				!present_at(sx - 1, sy),
			};
			bool const low_outer[4] = {
				is_low && !low_at(sx, sy - 1),
				is_low && !low_at(sx + 1, sy),
				is_low && !low_at(sx, sy + 1),
				is_low && !low_at(sx - 1, sy),
			};

			for (int dy = 0; dy < LatGen::TILE_H; ++dy) {
				int const hs = LatGen::Half_Span(dy);
				if (hs <= 0) continue;
				int const min_x = LatGen::TILE_W / 2 - hs;
				int const max_x = LatGen::TILE_W / 2 + hs;
				for (int dx = min_x; dx < max_x; ++dx) {
					unsigned char const idx = *px++;
					if (idx == 0) continue;
					bool const w = is_water_pal[idx];
					++sub_total;
					if (w) ++sub_water;

					// Invert gputerrain.cpp:1553-1556: px = 24 + 24*(u-v), py = 12*(u+v).
					float const u_plus_v = (static_cast<float>(dy) + 0.5f) / 12.0f;
					float const u_minus_v = (static_cast<float>(dx) + 0.5f - 24.0f) / 24.0f;
					float const u = 0.5f * (u_plus_v + u_minus_v);
					float const v = 0.5f * (u_plus_v - u_minus_v);

					// Sample mutually-disjoint middle edge strips (excluding corners to avoid cross-edge bleed).
					bool const on_edge[4] = {
						v < 0.25f && u >= 0.25f && u <= 0.75f,
						u > 0.75f && v >= 0.25f && v <= 0.75f,
						v > 0.75f && u >= 0.25f && u <= 0.75f,
						u < 0.25f && v >= 0.25f && v <= 0.75f,
					};
					for (int s = 0; s < 4; ++s) {
						if (!on_edge[s]) continue;
						if (outer[s]) {
							++side_total[s];
							if (w) ++side_water[s];
						}
						if (low_outer[s]) {
							++low_side_total[s];
							if (w) ++low_side_water[s];
						}
					}
				}
			}

			if (sub < 32 && sub_total > 0) {
				if (sub_water * 4 >= sub_total * 3) {
					out.AllWaterMask |= (1u << sub);
				} else if (sub_water * 10 < sub_total) {
					out.DrySubMask |= (1u << sub);
				}
			}
		}
	}

	if (out.Valid) {
		for (int s = 0; s < 4; ++s) {
			if (side_total[s] > 0 && side_water[s] * 2 >= side_total[s] && side_water[s] >= 4) {
				out.WaterSides |= static_cast<std::uint8_t>(1u << s);
			}
			if (low_side_total[s] > 0 && low_side_water[s] * 2 >= low_side_total[s] && low_side_water[s] >= 4) {
				out.LowWaterSides |= static_cast<std::uint8_t>(1u << s);
			}
		}
	}
	return out;
}

// ---- Canonical metadata tables (set-relative slots, cross-checked against Book::Shape) ----

struct CanonicalCliffSlot {
	int AnchorDX;
	int AnchorDY;
	std::uint8_t HighNeighbors;
	int Group;
	int EndCount;
	EdgePort Ends[2];
};

// Canonical 40 cliff slots matching MapClass::Place_Cliff (map.cpp:8682-8855) and RMGSlopes::SHAPES (rmgslopes.h:68-82).
constexpr CanonicalCliffSlot CLIFF_SLOTS[40] = {
	/*  0 CLIFF01 (2x3) */ {0, 0, DIR_E,            0, 2, {{0, 0, Side::NORTH, Side::EAST},  {1, 1, Side::EAST, Side::NORTH}}},
	/*  1 CLIFF02 (1x2) */ {0, 0, DIR_NE,           1, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 0, Side::EAST, Side::NORTH}}},
	/*  2 CLIFF03 (2x3) */ {0, 0, DIR_E,            0, 2, {{0, 0, Side::NORTH, Side::EAST},  {1, 1, Side::EAST, Side::NORTH}}},
	/*  3 CLIFF04 (2x3) */ {0, 0, DIR_E,            0, 2, {{0, 0, Side::NORTH, Side::EAST},  {1, 1, Side::EAST, Side::NORTH}}},
	/*  4 CLIFF05 (2x2) */ {0, 0, DIR_N,            2, 2, {{0, 0, Side::WEST, Side::NORTH},  {1, 0, Side::EAST, Side::NORTH}}},
	/*  5 CLIFF06 (2x2) */ {0, 0, DIR_N,            2, 2, {{0, 0, Side::WEST, Side::NORTH},  {1, 0, Side::EAST, Side::NORTH}}},
	/*  6 CLIFF07 (2x2) */ {0, 0, DIR_N,            2, 2, {{0, 0, Side::WEST, Side::NORTH},  {1, 0, Side::EAST, Side::NORTH}}},
	/*  7 CLIFF08 (1x2) */ {0, 0, DIR_N,            3, 2, {{0, 0, Side::WEST, Side::NORTH},  {0, 0, Side::EAST, Side::NORTH}}},
	/*  8 CLIFF09 (2x2) */ {0, 0, DIR_N | DIR_W,    4, 2, {{0, 0, Side::EAST, Side::NORTH},  {0, 0, Side::SOUTH, Side::WEST}}},
	/*  9 CLIFF10 (2x2) */ {0, 0, DIR_N | DIR_W,    4, 2, {{0, 0, Side::EAST, Side::NORTH},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 10 CLIFF11 (2x2) */ {0, 0, DIR_N | DIR_W,    4, 2, {{0, 0, Side::EAST, Side::NORTH},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 11 CLIFF12 (1x1) */ {0, 0, DIR_NW,           5, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::WEST, Side::NORTH}}},
	/* 12 CLIFF13 (1x1) */ {0, 0, DIR_NW,           5, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::WEST, Side::NORTH}}},
	/* 13 CLIFF14 (1x1) */ {0, 0, DIR_NW,           5, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::WEST, Side::NORTH}}},
	/* 14 CLIFF15 (2x2) */ {0, 0, DIR_W,            6, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 1, Side::SOUTH, Side::WEST}}},
	/* 15 CLIFF16 (2x2) */ {0, 0, DIR_W,            6, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 1, Side::SOUTH, Side::WEST}}},
	/* 16 CLIFF17 (2x2) */ {0, 0, DIR_W,            6, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 1, Side::SOUTH, Side::WEST}}},
	/* 17 CLIFF18 (2x1) */ {0, 0, DIR_W,            7, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 18 CLIFF19 (3x2) */ {0, 0, DIR_S,            8, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 1, Side::SOUTH, Side::WEST}}},
	/* 19 CLIFF20 (3x2) */ {0, 0, DIR_S,            8, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 1, Side::SOUTH, Side::WEST}}},
	/* 20 CLIFF21 (3x2) */ {0, 0, DIR_S,            8, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 1, Side::SOUTH, Side::WEST}}},
	/* 21 CLIFF22 (2x1) */ {0, 0, DIR_SW,           9, 2, {{0, 0, Side::WEST, Side::SOUTH},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 22 CLIFF23 (2x1) */ {0, 0, DIR_S,           10, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 0, Side::EAST, Side::SOUTH}}},
	/* 23 CLIFF24 (2x1) */ {0, 0, DIR_S,           10, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 0, Side::EAST, Side::SOUTH}}},
	/* 24 CLIFF25 (2x1) */ {0, 0, DIR_S,           10, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 0, Side::EAST, Side::SOUTH}}},
	/* 25 CLIFF26 (1x1) */ {0, 0, DIR_S,           11, 2, {{0, 0, Side::WEST, Side::SOUTH},  {0, 0, Side::EAST, Side::SOUTH}}},
	/* 26 CLIFF27 (2x2) */ {0, 0, DIR_SE,          12, 2, {{1, 0, Side::EAST, Side::SOUTH},  {0, 1, Side::SOUTH, Side::EAST}}},
	/* 27 CLIFF28 (2x2) */ {0, 0, DIR_NW,          13, 2, {{1, 0, Side::NORTH, Side::WEST},  {0, 1, Side::WEST, Side::NORTH}}},
	/* 28 CLIFF29 (1x1) */ {0, 0, DIR_SE,          14, 2, {{0, 0, Side::EAST, Side::SOUTH},  {0, 0, Side::SOUTH, Side::EAST}}},
	/* 29 CLIFF30 (1x1) */ {0, 0, DIR_SE,          14, 2, {{0, 0, Side::EAST, Side::SOUTH},  {0, 0, Side::SOUTH, Side::EAST}}},
	/* 30 CLIFF31 (2x2) */ {0, 0, DIR_SE,          12, 2, {{1, 0, Side::EAST, Side::SOUTH},  {0, 1, Side::SOUTH, Side::EAST}}},
	/* 31 CLIFF32 (2x2) */ {1, 0, DIR_NW,          13, 2, {{1, 0, Side::NORTH, Side::WEST},  {0, 1, Side::WEST, Side::NORTH}}},
	/* 32 CLIFF33 (1x1) */ {0, 0, DIR_E | DIR_S,   15, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 0, Side::WEST, Side::SOUTH}}},
	/* 33 CLIFF34 (1x1) */ {0, 0, DIR_N | DIR_W,   16, 2, {{0, 0, Side::EAST, Side::NORTH},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 34 CLIFF35 (1x2) */ {0, 0, DIR_E,           17, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 1, Side::SOUTH, Side::EAST}}},
	/* 35 CLIFF36 (1x2) */ {0, 0, DIR_E,           17, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 1, Side::SOUTH, Side::EAST}}},
	/* 36 CLIFF37 (1x2) */ {0, 0, DIR_E,           17, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 1, Side::SOUTH, Side::EAST}}},
	/* 37 CLIFF38 (1x1) */ {0, 0, DIR_E,           18, 2, {{0, 0, Side::NORTH, Side::EAST},  {0, 0, Side::SOUTH, Side::EAST}}},
	/* 38 CLIFF39 (1x1) */ {0, 0, DIR_N | DIR_E,   19, 2, {{0, 0, Side::WEST, Side::NORTH},  {0, 0, Side::SOUTH, Side::EAST}}},
	/* 39 CLIFF40 (1x1) */ {0, 0, DIR_S | DIR_W,   20, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::EAST, Side::SOUTH}}},
};

// WCliff23..28 (slots 22..27) joiners between WaterCliffs and dry CliffSet/ShorePieces.
constexpr CanonicalCliffSlot WCLIFF_JOINERS[6] = {
	/* 22 WCliff23 (2x3) */ {0, 0, DIR_E,         21, 2, {{0, 0, Side::NORTH, Side::EAST},  {1, 1, Side::EAST, Side::NORTH}}},
	/* 23 WCliff24 (1x2) */ {0, 0, DIR_N,         22, 2, {{0, 0, Side::WEST, Side::NORTH},  {0, 0, Side::EAST, Side::NORTH}}},
	/* 24 WCliff25 (2x1) */ {0, 0, DIR_W,         23, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 25 WCliff26 (2x1) */ {0, 0, DIR_W,         24, 2, {{0, 0, Side::NORTH, Side::WEST},  {0, 0, Side::SOUTH, Side::WEST}}},
	/* 26 WCliff27 (1x2) */ {0, 0, DIR_N,         25, 2, {{0, 0, Side::WEST, Side::NORTH},  {0, 0, Side::EAST, Side::NORTH}}},
	/* 27 WCliff28 (3x2) */ {0, 0, DIR_S,         26, 2, {{0, 0, Side::WEST, Side::SOUTH},  {1, 1, Side::SOUTH, Side::WEST}}},
};

// Canonical WaterSides for WaterCliffs slots 0..27 when ArtProbe is absent.
constexpr std::uint8_t WCLIFF_WATER_SIDES[28] = {
	/*  0..3  */ Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST), Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST), Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST),
	/*  4..7  */ Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH),
	/*  8..10 */ Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST),
	/* 11..13 */ Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST),
	/* 14..17 */ Side_Bit(Side::EAST), Side_Bit(Side::EAST), Side_Bit(Side::EAST), Side_Bit(Side::EAST),
	/* 18..21 */ Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), Side_Bit(Side::EAST),
	/* 22..27 */ Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST), Side_Bit(Side::EAST) | Side_Bit(Side::NORTH),
	             Side_Bit(Side::EAST) | Side_Bit(Side::SOUTH), Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), Side_Bit(Side::EAST),
};

// CrystalCliff (6 slots) mapping to canonical CliffSet slots (verified from TMP shapes).
constexpr int CRYSTAL_TO_CLIFF_SLOT[6] = {4, 4, 8, 11, 14, 14};

// Canonical 42 shore slots matching Place_Shore, ShorePieceOffsets, ShorePieceGroups (map.cpp:9196-9380) and RMGWays::SHORES.
struct CanonicalShoreSlot {
	int AnchorDX;
	int AnchorDY;
	std::uint8_t WaterNeighbors;
	std::uint8_t WaterSides;
	int Group;
	int Pass;
};

constexpr CanonicalShoreSlot SHORE_SLOTS[42] = {
	/*  0 */ { 0, -1, DIR_S,                                        Side_Bit(Side::SOUTH),                         0, 1},
	/*  1 */ { 0, -1, DIR_S,                                        Side_Bit(Side::SOUTH),                         0, 1},
	/*  2 */ { 0, -1, DIR_S,                                        Side_Bit(Side::SOUTH),                         0, 1},
	/*  3 */ { 0, -1, DIR_S,                                        Side_Bit(Side::SOUTH),                         1, 1},
	/*  4 */ { 0, -2, DIR_W | DIR_S | DIR_SE,                       Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST),  2, 2},
	/*  5 */ {-1, -2, DIR_S | DIR_E,                                Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST),  3, 2},
	/*  6 */ {-1, -1, DIR_S | DIR_E | DIR_NE | DIR_SW,              Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST),  4, 2},
	/*  7 */ {-1, -1, DIR_S | DIR_E | DIR_NE | DIR_SW,              Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST),  4, 2},
	/*  8 */ {-1,  0, DIR_E,                                        Side_Bit(Side::EAST),                          5, 1},
	/*  9 */ {-1,  0, DIR_E,                                        Side_Bit(Side::EAST),                          5, 1},
	/* 10 */ {-1,  0, DIR_E,                                        Side_Bit(Side::EAST),                          5, 1},
	/* 11 */ {-1,  0, DIR_E,                                        Side_Bit(Side::EAST),                          6, 1},
	/* 12 */ {-2, -1, DIR_S | DIR_E | DIR_NE,                       Side_Bit(Side::EAST) | Side_Bit(Side::SOUTH),  7, 2},
	/* 13 */ {-2,  0, DIR_N | DIR_E | DIR_SE,                       Side_Bit(Side::EAST) | Side_Bit(Side::NORTH),  8, 2},
	/* 14 */ {-1,  0, DIR_N | DIR_E | DIR_NW | DIR_SE,              Side_Bit(Side::NORTH) | Side_Bit(Side::EAST),  9, 2},
	/* 15 */ {-1,  0, DIR_N | DIR_E | DIR_NW | DIR_SE,              Side_Bit(Side::NORTH) | Side_Bit(Side::EAST),  9, 2},
	/* 16 */ { 0,  0, DIR_N,                                        Side_Bit(Side::NORTH),                        10, 1},
	/* 17 */ { 0,  0, DIR_N,                                        Side_Bit(Side::NORTH),                        10, 1},
	/* 18 */ { 0,  0, DIR_N,                                        Side_Bit(Side::NORTH),                        10, 1},
	/* 19 */ { 0,  0, DIR_N,                                        Side_Bit(Side::NORTH),                        11, 1},
	/* 20 */ { 0,  0, DIR_N | DIR_W | DIR_NE,                       Side_Bit(Side::NORTH) | Side_Bit(Side::WEST), 12, 2},
	/* 21 */ {-1,  0, DIR_N | DIR_E,                                Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), 13, 2},
	/* 22 */ { 0,  0, DIR_N | DIR_W | DIR_NE | DIR_SW,              Side_Bit(Side::NORTH) | Side_Bit(Side::WEST), 14, 2},
	/* 23 */ { 0,  0, DIR_N | DIR_W | DIR_NE | DIR_SW,              Side_Bit(Side::NORTH) | Side_Bit(Side::WEST), 14, 2},
	/* 24 */ { 0,  0, DIR_W,                                        Side_Bit(Side::WEST),                         15, 1},
	/* 25 */ { 0,  0, DIR_W,                                        Side_Bit(Side::WEST),                         15, 1},
	/* 26 */ { 0,  0, DIR_W,                                        Side_Bit(Side::WEST),                         15, 1},
	/* 27 */ { 0,  0, DIR_W,                                        Side_Bit(Side::WEST),                         16, 1},
	/* 28 */ { 0, -1, DIR_W | DIR_S,                                Side_Bit(Side::WEST) | Side_Bit(Side::SOUTH), 17, 2},
	/* 29 */ { 0,  0, DIR_N | DIR_W,                                Side_Bit(Side::WEST) | Side_Bit(Side::NORTH), 18, 2},
	/* 30 */ { 0, -1, DIR_W | DIR_S | DIR_NW | DIR_SE,              Side_Bit(Side::WEST) | Side_Bit(Side::SOUTH), 19, 2},
	/* 31 */ { 0, -1, DIR_W | DIR_S | DIR_NW | DIR_SE,              Side_Bit(Side::WEST) | Side_Bit(Side::SOUTH), 19, 2},
	/* 32 */ {-1, -1, DIR_SE,                                       Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), 20, 1},
	/* 33 */ {-1, -1, DIR_SE,                                       Side_Bit(Side::SOUTH) | Side_Bit(Side::EAST), 20, 1},
	/* 34 */ {-1,  0, DIR_NE,                                       Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), 21, 1},
	/* 35 */ {-1,  0, DIR_NE,                                       Side_Bit(Side::NORTH) | Side_Bit(Side::EAST), 21, 1},
	/* 36 */ { 0,  0, DIR_NW,                                       Side_Bit(Side::NORTH) | Side_Bit(Side::WEST), 22, 1},
	/* 37 */ { 0,  0, DIR_NW,                                       Side_Bit(Side::NORTH) | Side_Bit(Side::WEST), 22, 1},
	/* 38 */ { 0, -1, DIR_SW,                                       Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST), 23, 1},
	/* 39 */ { 0, -1, DIR_SW,                                       Side_Bit(Side::SOUTH) | Side_Bit(Side::WEST), 23, 1},
	/* 40 */ { 0,  0, DIR_S,                                        Side_Bit(Side::SOUTH),                        24, 1},
	/* 41 */ { 0,  0, DIR_S,                                        Side_Bit(Side::SOUTH),                        25, 1},
};

Side Side_From_Rmg(int rmg_side) noexcept
{
	switch (rmg_side) {
	case RMGRoads::NORTH: return Side::NORTH;
	case RMGRoads::EAST:  return Side::EAST;
	case RMGRoads::SOUTH: return Side::SOUTH;
	case RMGRoads::WEST:  return Side::WEST;
	default:              return Side::NORTH;
	}
}

// Infers which side of an end port is dry land for a shore piece (slots 0..39).
Side Shore_Land_Side(int plain_slot, int end_idx) noexcept
{
	if (plain_slot < 0 || plain_slot >= 40) return Side::NORTH;
	if (RMGWays::Is_Straight(plain_slot)) {
		return Side_From_Rmg(RMGWays::Inland(plain_slot));
	}
	// Corners and shifts: choose the perpendicular side to Ends[end_idx] opposite WaterSides.
	Side const toward = Side_From_Rmg(RMGWays::SHORES[plain_slot].Ends[end_idx]);
	std::uint8_t const ws = SHORE_SLOTS[plain_slot].WaterSides;
	Side const cand[2] = {
		static_cast<Side>((static_cast<int>(toward) + 1) & 3),
		static_cast<Side>((static_cast<int>(toward) + 3) & 3),
	};
	for (Side c : cand) {
		if ((ws & Side_Bit(c)) == 0) return c;
	}
	return cand[0];
}

int Derive_Set_Drop(LandPlan::Book const & base, TileSet const & set, int max_slots) noexcept
{
	int drop = 0;
	int const lim = std::min(set.Count, max_slots);
	for (int i = 0; i < lim; ++i) {
		TileShape const & shape = base.Shape(set.First + i);
		if (!shape.Exists()) continue;
		for (SubShape const & sub : shape.Subs) {
			if (sub.Present && sub.Height > drop) drop = sub.Height;
		}
	}
	return drop;
}

void Fill_Cliff_Masks(TileShape const & shape, int drop, std::uint32_t & present, std::uint32_t & high, std::uint32_t & low) noexcept
{
	present = 0;
	high = 0;
	low = 0;
	int const cells = std::min(32, shape.Width * shape.Height);
	for (int i = 0; i < cells; ++i) {
		SubShape const & sub = shape.Subs[static_cast<std::size_t>(i)];
		if (!sub.Present) continue;
		present |= (1u << i);
		if (drop > 0 && sub.Height >= drop) high |= (1u << i);
		else if (sub.Height == 0) low |= (1u << i);
	}
}

void Add_Cliff_Family(LandPlan::Book const & base, TileSet const & set, int further, bool is_water_cliff, bool is_crystal,
	ArtProbe const & art, std::vector<CliffPiece> & out)
{
	int const drop_slots = is_crystal ? std::min(set.Count, 6)
		: is_water_cliff ? std::min(set.Count, 22)
		: std::min(set.Count, 40);
	int const drop = Derive_Set_Drop(base, set, drop_slots);
	if (drop <= 0) return;

	for (int slot = 0; slot < set.Count; ++slot) {
		int const tile = set.First + slot;
		TileShape const & shape = base.Shape(tile);
		if (!shape.Exists()) continue;

		CanonicalCliffSlot const * meta = nullptr;
		int group_override = -1;
		bool joiner = false;

		if (is_crystal) {
			if (slot >= 6) continue;
			int const cslot = CRYSTAL_TO_CLIFF_SLOT[slot];
			// Cross-check TMP shape dimensions against canonical RMGSlopes shape.
			if (shape.Width != RMGSlopes::SHAPES[cslot].Width || shape.Height != RMGSlopes::SHAPES[cslot].Height) continue;
			meta = &CLIFF_SLOTS[cslot];
		} else if (is_water_cliff) {
			if (slot < 22) {
				if (shape.Width != RMGSlopes::SHAPES[slot].Width || shape.Height != RMGSlopes::SHAPES[slot].Height) continue;
				meta = &CLIFF_SLOTS[slot];
			} else if (slot < 28) {
				meta = &WCLIFF_JOINERS[slot - 22];
				joiner = true;
			} else {
				continue;
			}
		} else if (further >= 0) {
			HalfCliff::PlainPiece const plain = HalfCliff::Plain_Piece(further, slot);
			if (plain.Set != HalfCliff::PlainSet::CLIFF && plain.Set != HalfCliff::PlainSet::HALF_CLIFF) continue;
			if (plain.Piece < 0 || plain.Piece >= 40) continue;
			if (shape.Width != RMGSlopes::SHAPES[plain.Piece].Width || shape.Height != RMGSlopes::SHAPES[plain.Piece].Height) continue;
			meta = &CLIFF_SLOTS[plain.Piece];
			if (slot >= 40) group_override = 100 + slot;
		} else {
			if (slot >= 40) continue;
			if (shape.Width != RMGSlopes::SHAPES[slot].Width || shape.Height != RMGSlopes::SHAPES[slot].Height) continue;
			meta = &CLIFF_SLOTS[slot];
		}

		CliffPiece piece;
		piece.Tile = tile;
		piece.SetNumber = set.Number;
		piece.Slot = slot;
		piece.Width = shape.Width;
		piece.Height = shape.Height;
		piece.Drop = drop;
		Fill_Cliff_Masks(shape, drop, piece.PresentMask, piece.HighMask, piece.LowMask);
		if (piece.PresentMask == 0) continue;

		piece.AnchorDX = meta->AnchorDX;
		piece.AnchorDY = meta->AnchorDY;
		piece.HighNeighbors = meta->HighNeighbors;
		piece.Group = (group_override >= 0) ? group_override : meta->Group;
		piece.EndCount = meta->EndCount;
		piece.Ends[0] = meta->Ends[0];
		piece.Ends[1] = meta->Ends[1];
		piece.BackFace = (piece.PresentMask != 0 && piece.HighMask == piece.PresentMask && piece.LowMask == 0);
		piece.WaterFoot = is_water_cliff;
		piece.Joiner = joiner;

		if (is_water_cliff) {
			ArtTileStats const stats = Probe_Tile_Art(art, tile, shape, piece.LowMask);
			if (stats.Valid && stats.LowWaterSides != 0) {
				piece.WaterSides = stats.LowWaterSides;
			} else if (stats.Valid && stats.WaterSides != 0) {
				piece.WaterSides = stats.WaterSides;
			} else if (slot < 28) {
				piece.WaterSides = WCLIFF_WATER_SIDES[slot];
			}
		}

		out.push_back(piece);
	}
}

void Add_Shore_Family(LandPlan::Book const & base, TileSet const & set, int further, bool has_water_art,
	ArtProbe const & art, std::vector<ShorePiece> & out)
{
	for (int slot = 0; slot < set.Count; ++slot) {
		int const tile = set.First + slot;
		TileShape const & shape = base.Shape(tile);
		if (!shape.Exists()) continue;

		int plain_slot = slot;
		int group_override = -1;
		if (further >= 0) {
			HalfCliff::PlainPiece const plain = HalfCliff::Plain_Piece(further, slot);
			if (plain.Set != HalfCliff::PlainSet::SHORE || plain.Piece < 0 || plain.Piece >= 40) continue;
			plain_slot = plain.Piece;
			if (slot >= 40) group_override = 100 + slot;
		} else if (slot >= 42) {
			continue;
		}

		if (plain_slot < 40) {
			// Cross-check TMP shape dimensions against canonical RMGWays::SHORES[plain_slot].
			if (shape.Width != RMGWays::SHORES[plain_slot].Width || shape.Height != RMGWays::SHORES[plain_slot].Height) {
				continue;
			}
		}

		ShorePiece piece;
		piece.Tile = tile;
		piece.SetNumber = set.Number;
		piece.Slot = slot;
		piece.Width = shape.Width;
		piece.Height = shape.Height;

		int const cells = std::min(32, shape.Width * shape.Height);
		for (int i = 0; i < cells; ++i) {
			SubShape const & sub = shape.Subs[static_cast<std::size_t>(i)];
			if (!sub.Present) continue;
			piece.PresentMask |= (1u << i);
			if (sub.Kind == Ground::WATER) piece.WaterSubMask |= (1u << i);
			if (sub.Kind == Ground::CLEAR || sub.Kind == Ground::ROAD || sub.Kind == Ground::ROUGH) {
				piece.LandSubMask |= (1u << i);
			}
		}
		if (piece.PresentMask == 0) continue;

		CanonicalShoreSlot const & meta = SHORE_SLOTS[plain_slot];
		piece.AnchorDX = meta.AnchorDX;
		piece.AnchorDY = meta.AnchorDY;
		piece.WaterNeighbors = meta.WaterNeighbors;
		piece.WaterSides = meta.WaterSides;
		piece.Group = (group_override >= 0) ? group_override : meta.Group;
		piece.Pass = meta.Pass;

		if (plain_slot < 40) {
			RMGWays::ShorePiece const & rmg = RMGWays::SHORES[plain_slot];
			piece.EndCount = 2;
			piece.Ends[0] = EdgePort{rmg.Way[0].X, rmg.Way[0].Y, Side_From_Rmg(rmg.Ends[0]), Shore_Land_Side(plain_slot, 0)};
			piece.Ends[1] = EdgePort{rmg.Way[rmg.Count - 1].X, rmg.Way[rmg.Count - 1].Y, Side_From_Rmg(rmg.Ends[1]), Shore_Land_Side(plain_slot, 1)};
			// If LandSubMask had no CLEAR/ROAD/ROUGH (e.g. all-BEACH ShorePieces), mark the dry rim cells from Way.
			if (piece.LandSubMask == 0) {
				for (int w = 0; w < rmg.Count; ++w) {
					int const sub = rmg.Way[w].Y * shape.Width + rmg.Way[w].X;
					if (sub >= 0 && sub < 32 && ((piece.PresentMask >> sub) & 1u) != 0 && ((piece.WaterSubMask >> sub) & 1u) == 0) {
						piece.LandSubMask |= (1u << sub);
					}
				}
			}
		}

		if (has_water_art) {
			ArtTileStats const stats = Probe_Tile_Art(art, tile, shape, piece.PresentMask);
			if (stats.Valid) {
				piece.WaterSubMask |= stats.AllWaterMask;
				if (stats.WaterSides != 0) piece.WaterSides = stats.WaterSides;
			}
		}

		out.push_back(piece);
	}
}

void Add_Ice_Shore_Family(LandPlan::Book const & base, TileSet const & set, std::vector<ShorePiece> & out)
{
	// Precompute minimal Dir8 water/ice neighbor mask for each IceSetLut slot (1..46).
	std::array<std::uint8_t, 48> best_mask{};
	std::array<int, 48> best_pop{};
	best_pop.fill(99);
	for (int idx = 0; idx < 256; ++idx) {
		int const s = static_cast<int>(ICE_SET_LUT[idx]);
		if (s <= 0 || s >= 48) continue;
		std::uint8_t const d8 = Ice_Index_To_Dir8(idx);
		int const pop = Popcount8(d8);
		if (pop < best_pop[static_cast<std::size_t>(s)]) {
			best_pop[static_cast<std::size_t>(s)] = pop;
			best_mask[static_cast<std::size_t>(s)] = d8;
		}
	}

	for (int slot = 0; slot < set.Count; ++slot) {
		int const tile = set.First + slot;
		TileShape const & shape = base.Shape(tile);
		if (!shape.Exists() || shape.Width != 1 || shape.Height != 1) continue;

		ShorePiece piece;
		piece.Tile = tile;
		piece.SetNumber = set.Number;
		piece.Slot = slot;
		piece.Width = 1;
		piece.Height = 1;
		piece.PresentMask = 1u;
		piece.LandSubMask = 1u;
		piece.AnchorDX = 0;
		piece.AnchorDY = 0;
		piece.Group = slot;
		piece.Pass = 1;

		if (slot < 48 && best_pop[static_cast<std::size_t>(slot)] < 99) {
			std::uint8_t const d8 = best_mask[static_cast<std::size_t>(slot)];
			piece.WaterNeighbors = d8;
			std::uint8_t ws = 0;
			if (d8 & DIR_N) ws |= Side_Bit(Side::NORTH);
			if (d8 & DIR_E) ws |= Side_Bit(Side::EAST);
			if (d8 & DIR_S) ws |= Side_Bit(Side::SOUTH);
			if (d8 & DIR_W) ws |= Side_Bit(Side::WEST);
			piece.WaterSides = ws;

			// Cardinal straight pieces carry two contour ends along the perpendicular axis.
			if (ws == Side_Bit(Side::NORTH) || ws == Side_Bit(Side::SOUTH)) {
				Side const land_side = (ws == Side_Bit(Side::NORTH)) ? Side::SOUTH : Side::NORTH;
				piece.EndCount = 2;
				piece.Ends[0] = EdgePort{0, 0, Side::WEST, land_side};
				piece.Ends[1] = EdgePort{0, 0, Side::EAST, land_side};
			} else if (ws == Side_Bit(Side::EAST) || ws == Side_Bit(Side::WEST)) {
				Side const land_side = (ws == Side_Bit(Side::EAST)) ? Side::WEST : Side::EAST;
				piece.EndCount = 2;
				piece.Ends[0] = EdgePort{0, 0, Side::NORTH, land_side};
				piece.Ends[1] = EdgePort{0, 0, Side::SOUTH, land_side};
			}
		}
		out.push_back(piece);
	}
}

bool Has_Real_Ice_Shore(LandPlan::Book const & base) noexcept
{
	TileSet const * const ice_shore = base.Set("IceShoreSet");
	TileSet const * const ice1 = base.Set("Ice1Set");
	TileSet const * const ice2 = base.Set("Ice2Set");
	if (ice_shore == nullptr || ice1 == nullptr) return false;
	if (ice_shore->Number == ice1->Number) return false;
	if (ice2 != nullptr && ice_shore->Number == ice2->Number) return false;
	return ice_shore->Count >= 47;
}

// ---- Choice & family resolution ----

struct CliffFamily {
	int ChoiceId = -1;
	int SetNumber = -1;
	int BackSetNumber = -1;
	int Drop = 0;
	bool IsWaterCliff = false;
	bool IsCrystal = false;
	std::string Name;
};

bool Has_Cliff_Set(Book const & book, int set_number) noexcept
{
	for (CliffPiece const & p : book.Cliffs) {
		if (p.SetNumber == set_number) return true;
	}
	return false;
}

int Cliff_Set_Drop(Book const & book, int set_number) noexcept
{
	for (CliffPiece const & p : book.Cliffs) {
		if (p.SetNumber == set_number && p.Drop > 0) return p.Drop;
	}
	return 0;
}

int First_Card_Tile(Book const & book, int set_number, int preferred_slot) noexcept
{
	int fallback = -1;
	for (CliffPiece const & p : book.Cliffs) {
		if (p.SetNumber != set_number) continue;
		if (p.Slot == preferred_slot) return p.Tile;
		if (fallback < 0) fallback = p.Tile;
	}
	return fallback;
}

std::vector<CliffFamily> Gather_Cliff_Families(LandPlan::Book const & base, Book const & book)
{
	std::vector<CliffFamily> out;
	TileSet const * const cliff_set = base.Set("CliffSet");
	int const cliff_num = cliff_set ? cliff_set->Number : -1;

	if (cliff_set != nullptr && Has_Cliff_Set(book, cliff_set->Number)) {
		out.push_back(CliffFamily{CHOICE_CLIFF, cliff_set->Number, cliff_set->Number,
			Cliff_Set_Drop(book, cliff_set->Number), false, false, "Cliff"});
	}

	TileSet const * half_set = base.Set("HalfCliffSet");
	if (half_set == nullptr) half_set = base.Set(HalfCliff::CLIFF_SET);
	if (half_set != nullptr && Has_Cliff_Set(book, half_set->Number)) {
		out.push_back(CliffFamily{CHOICE_HALF_CLIFF, half_set->Number, half_set->Number,
			Cliff_Set_Drop(book, half_set->Number), false, false, "Half cliff"});
	}

	TileSet const * const water_set = base.Set("WaterCliffs");
	if (water_set != nullptr && Has_Cliff_Set(book, water_set->Number)) {
		out.push_back(CliffFamily{CHOICE_WATER_CLIFF, water_set->Number, cliff_num,
			Cliff_Set_Drop(book, water_set->Number), true, false, "Water cliff"});
	}

	TileSet const * const crystal_set = base.Set("CrystalCliff");
	if (crystal_set != nullptr && Has_Cliff_Set(book, crystal_set->Number) && cliff_num >= 0) {
		out.push_back(CliffFamily{CHOICE_CRYSTAL_CLIFF, crystal_set->Number, cliff_num,
			Cliff_Set_Drop(book, crystal_set->Number), false, true, "Crystal cliff"});
	}

	int const ret_set_num = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_RETAINING_WALLS].Set;
	if (Has_Cliff_Set(book, ret_set_num)) {
		TileSet const * const ts = base.Set(ret_set_num);
		std::string name = (ts != nullptr && !ts->Name.empty()) ? ts->Name : std::string("Retaining wall");
		out.push_back(CliffFamily{CHOICE_RETAINING_WALL, ret_set_num, ret_set_num,
			Cliff_Set_Drop(book, ret_set_num), false, false, std::move(name)});
	}

	// Theatre slopes (full and half for each SlopeKind).
	for (int k = 1; k < HalfCliff::SLOPE_KINDS; ++k) {
		int const pair[2] = {HalfCliff::SLOPE_SETS[k].Full, HalfCliff::SLOPE_SETS[k].Half};
		for (int half = 0; half < 2; ++half) {
			int const f = pair[half];
			if (f < 0 || f >= HalfCliff::FURTHER_COUNT) continue;
			int const sn = HalfCliff::FURTHER_SETS[f].Set;
			if (!Has_Cliff_Set(book, sn)) continue;
			TileSet const * const ts = base.Set(sn);
			std::string name = (ts != nullptr && !ts->Name.empty()) ? ts->Name : std::string(half ? "Half slope" : "Slope");
			int const cid = CHOICE_SLOPE_FIRST + (k - 1) * 2 + half;
			out.push_back(CliffFamily{cid, sn, sn, Cliff_Set_Drop(book, sn), false, false, std::move(name)});
		}
	}
	return out;
}

bool Find_Cliff_Family(LandPlan::Book const & base, Book const & book, int choice, CliffFamily & out)
{
	for (CliffFamily const & fam : Gather_Cliff_Families(base, book)) {
		if (fam.ChoiceId == choice) {
			out = fam;
			return true;
		}
	}
	return false;
}

// Lookup piece by (SetNumber, Slot) in Book::Cliffs.
CliffPiece const * Find_Cliff_Slot(Book const & book, int set_number, int slot) noexcept
{
	if (set_number < 0 || slot < 0) return nullptr;
	for (CliffPiece const & p : book.Cliffs) {
		if (p.SetNumber == set_number && p.Slot == slot) return &p;
	}
	return nullptr;
}

// ---- Tile/overlay classification & standing checks (shared single rule in landbrush.h) ----

std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(y);
}

bool Equal_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}

bool Is_Tiberium_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_LARGE_TIBERIUM01 && ov <= OVERLAY_LARGE_TIBERIUM12)
		|| (ov >= OVERLAY_TIBERIUM01 && ov <= OVERLAY_TIBERIUM20)
		|| (ov >= OVERLAY_TIBERIUM2_01 && ov <= OVERLAY_TIBERIUM2_20)
		|| (ov >= OVERLAY_TIBERIUM3_01 && ov <= OVERLAY_TIBERIUM3_20);
}

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	return ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2
		|| ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2
		|| (ov >= OVERLAY_LOWBRIDGE_01 && ov <= OVERLAY_LOWBRIDGE_28)
		|| (ov >= OVERLAY_LOWBRIDGE_FAKE_END1 && ov <= OVERLAY_LOWBRIDGE_FAKE_END4)
		|| (ov >= OVERLAY_NARROW_LOWBRIDGE_01 && ov <= OVERLAY_NARROW_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_SINGLE_LOWBRIDGE_01 && ov <= OVERLAY_SINGLE_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_HIGHBRIDGE_TWO_EW && ov <= OVERLAY_ELEVRAIL_RAMP);
}

bool Is_Rail_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_16)
		|| (ov >= OVERLAY_TRAIN_TUNNEL_01 && ov <= OVERLAY_TRAIN_TUNNEL_04);
}

bool Is_Wall_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_SANDBAG_WALL && ov <= OVERLAY_WOOD_WALL)
		|| ov == OVERLAY_FENCE || ov == OVERLAY_NOD_WALL;
}

char const * Overlay_Block_Reason(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE || Is_Tiberium_Overlay(ov)) return nullptr;
	if (Is_Bridge_Overlay(ov)) return "A bridge is in the way.";
	if (Is_Rail_Overlay(ov)) return "A railway is in the way.";
	if (Is_Wall_Overlay(ov)) return "A wall is in the way.";
	return "Something is in the way.";
}

bool In_Key_Set(LandPlan::Book const & base, std::string_view key, std::int32_t tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return false;
	TileSet const * const ts = base.Set(key);
	return ts != nullptr && tile >= ts->First && tile < ts->First + ts->Count;
}

bool Is_Cliff_Ramp_Or_Wall(LandPlan::Book const & base, std::int32_t tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return false;
	if (In_Key_Set(base, "SlopeSetPieces", tile) || In_Key_Set(base, "SlopeSetPieces2", tile)
		|| In_Key_Set(base, "CliffRamps", tile) || In_Key_Set(base, "HalfCliffRamps", tile)
		|| In_Key_Set(base, "DestroyableCliffs", tile) || In_Key_Set(base, "WaterCaves", tile)
		|| HalfCliff::Role_Of_Tile(tile) == HalfCliff::Role::RAMP) {
		return true;
	}
	int const f = HalfCliff::Further_Of_Tile(tile);
	return f == HalfCliff::FURTHER_CURVED_RAMPS || f == HalfCliff::FURTHER_SLOPE_FLANKS;
}
bool Is_Water_Tile(LandPlan::Book const & base, std::int32_t tile) noexcept
{
	return In_Key_Set(base, "WaterSet", tile);
}

int Clear_Tile_Id(LandPlan::Book const & base) noexcept
{
	TileSet const * const cs = base.Set("ClearTile");
	return (cs != nullptr && cs->Count > 0) ? cs->First : 0;
}

int Water_1x1_Tile(LandPlan::Book const & base, int variant) noexcept
{
	TileSet const * const ws = base.Set("WaterSet");
	if (ws == nullptr || ws->Count <= 0) return -1;
	int singles[32];
	int count = 0;
	for (int i = 0; i < ws->Count && count < 32; ++i) {
		TileShape const & sh = base.Shape(ws->First + i);
		if (sh.Exists() && sh.Width == 1 && sh.Height == 1) {
			singles[count++] = ws->First + i;
		}
	}
	if (count > 0) {
		int const idx = ((variant % count) + count) % count;
		return singles[idx];
	}
	return ws->First;
}

char const * Protected_Tile_Reason(LandPlan::Book const & base, Book const & book, std::int32_t tile, std::uint8_t subtile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return nullptr;

	// Bridges.
	if (In_Key_Set(base, "BridgeSet", tile) || In_Key_Set(base, "TrainBridgeSet", tile) || In_Key_Set(base, "NarrowBridgeSet", tile)) {
		return "A bridge is in the way.";
	}
	int const further = HalfCliff::Further_Of_Tile(tile);
	if (further == HalfCliff::FURTHER_SMALL_BRIDGES || further == HalfCliff::FURTHER_SUSPENSION_BRIDGES) {
		return "A bridge is in the way.";
	}

	// Tunnels.
	if (In_Key_Set(base, "Tunnels", tile) || In_Key_Set(base, "TrackTunnels", tile)
		|| In_Key_Set(base, "DirtTunnels", tile) || In_Key_Set(base, "DirtTrackTunnels", tile)
		|| (further >= HalfCliff::FURTHER_LIT_ROAD_TUNNELS && further <= HalfCliff::FURTHER_LIT_RAIL_TUNNELS)
		|| HalfCliff::Is_ElevRail_Tunnel(further)) {
		return "A tunnel is in the way.";
	}

	// Cliff ramps & half cliff ramps.
	if (In_Key_Set(base, "SlopeSetPieces", tile) || In_Key_Set(base, "SlopeSetPieces2", tile)
		|| In_Key_Set(base, "CliffRamps", tile) || In_Key_Set(base, "HalfCliffRamps", tile)
		|| HalfCliff::Role_Of_Tile(tile) == HalfCliff::Role::RAMP
		|| further == HalfCliff::FURTHER_CURVED_RAMPS || further == HalfCliff::FURTHER_SLOPE_FLANKS) {
		return "A ramp is in the way.";
	}

	// Roads.
	if (In_Key_Set(base, "PavedRoads", tile) || In_Key_Set(base, "PavedRoadEnds", tile)
		|| In_Key_Set(base, "PavedRoadSlopes", tile) || In_Key_Set(base, "Medians", tile)
		|| In_Key_Set(base, "DirtRoadCurve", tile) || In_Key_Set(base, "DirtRoadJunction", tile)
		|| In_Key_Set(base, "DirtRoadStraight", tile) || In_Key_Set(base, "DirtRoadSlopes", tile)
		|| further == HalfCliff::FURTHER_WIDE_ROADS || further == HalfCliff::FURTHER_NARROW_ROADS
		|| further == HalfCliff::FURTHER_FOOTPATHS || HalfCliff::Is_Crosswalk_Set(further)) {
		return "A road is in the way.";
	}

	// Monorail / rail tiles.
	if (In_Key_Set(base, "MonorailSlopes", tile)) {
		return "A railway is in the way.";
	}

	// Standing cliffs & shores.
	if (book.Cliff_Of(tile) != nullptr || In_Key_Set(base, "DestroyableCliffs", tile)) {
		return "A cliff is in the way.";
	}
	if (book.Shore_Of(tile) != nullptr) {
		return "A shore is in the way.";
	}

	TileShape const & sh = base.Shape(tile);
	if (sh.Exists() && subtile < sh.Subs.size() && sh.Subs[subtile].Present) {
		Ground const k = sh.Subs[subtile].Kind;
		if (k == Ground::TUNNEL) return "A tunnel is in the way.";
		if (k == Ground::RAIL) return "A railway is in the way.";
		if (k == Ground::ROAD) return "A road is in the way.";
	}
	return nullptr;
}

bool Has_Tube_At(Land const & land, Place p) noexcept
{
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}

enum class StandKind : std::uint8_t { NONE = 0, BUILDING, TREE, UNIT, OTHER };

struct StandingIndex {
	std::unordered_map<std::uint64_t, StandKind> Map;

	explicit StandingIndex(std::vector<Standing> const & list)
	{
		if (list.empty()) return;
		Map.reserve(list.size() * 4);
		for (Standing const & s : list) {
			StandKind kind = StandKind::OTHER;
			if (Equal_NoCase(s.Section, "Structures")) kind = StandKind::BUILDING;
			else if (Equal_NoCase(s.Section, "Terrain")) kind = StandKind::TREE;
			else if (Equal_NoCase(s.Section, "Units") || Equal_NoCase(s.Section, "Infantry") || Equal_NoCase(s.Section, "Aircraft")) {
				kind = StandKind::UNIT;
			}
			for (Place const & p : s.Cells) {
				auto & slot = Map[Pack_Place(p.X, p.Y)];
				// Prefer stricter blocker priority (BUILDING > TREE > UNIT > OTHER).
				if (slot == StandKind::NONE || static_cast<int>(kind) < static_cast<int>(slot)) {
					slot = kind;
				}
			}
		}
	}

	StandKind At(int x, int y) const noexcept
	{
		if (Map.empty()) return StandKind::NONE;
		auto const it = Map.find(Pack_Place(x, y));
		return it == Map.end() ? StandKind::NONE : it->second;
	}
};

char const * Stand_Reason(StandKind k) noexcept
{
	switch (k) {
	case StandKind::BUILDING: return "A building is in the way.";
	case StandKind::TREE:     return "A tree is in the way.";
	case StandKind::UNIT:     return "A unit is in the way.";
	case StandKind::OTHER:    return "Something is in the way.";
	default:                  return nullptr;
	}
}

bool Is_Half_Rock_Cell(LandPlan::Book const & base, Book const & book, MapLand::Cell const & c) noexcept
{
	if (c.Tile == MapLand::TILE_NONE || c.Tile < 0) return false;
	if (CliffPiece const * cp = book.Cliff_Of(c.Tile)) {
		return cp->Drop == HalfCliff::LEVELS;
	}
	if (HalfCliff::Role_Of_Tile(c.Tile) != HalfCliff::Role::NONE) {
		TileShape const & sh = base.Shape(c.Tile);
		return sh.Exists() && c.SubTile < sh.Subs.size() && sh.Subs[c.SubTile].Kind == Ground::ROCK;
	}
	int const f = HalfCliff::Further_Of_Tile(c.Tile);
	if (f == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Half_Slope(f)) return true;
	if (f == HalfCliff::FURTHER_CURVED_RAMPS) {
		return RMGRamps::Is_Half_Bank_Cell(c.Tile - HalfCliff::FURTHER_SETS[f].FirstTile, c.SubTile);
	}
	if (f == HalfCliff::FURTHER_SLOPE_FLANKS) {
		return !HalfCliff::Is_Flank_Full(c.Tile - HalfCliff::FURTHER_SETS[f].FirstTile);
	}
	return false;
}

SubShape Read_Sub(LandPlan::Book const & base, MapLand::Cell const & c) noexcept
{
	if (c.Tile == MapLand::TILE_NONE || c.Tile < 0) return SubShape{true, 0, Ground::CLEAR, 0};
	TileShape const & sh = base.Shape(c.Tile);
	if (sh.Exists() && c.SubTile < sh.Subs.size() && sh.Subs[c.SubTile].Present) {
		return sh.Subs[c.SubTile];
	}
	return SubShape{true, 0, Ground::CLEAR, 0};
}

// ---- Deterministic PRNG ----

struct SplitMix32 {
	std::uint32_t State;

	explicit SplitMix32(std::uint32_t seed) noexcept : State(seed ? seed : 0x9E3779B9u) {}

	std::uint32_t Next() noexcept
	{
		std::uint32_t z = (State += 0x9E3779B9u);
		z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
		z = (z ^ (z >> 13)) * 0xC2B2AE35u;
		return z ^ (z >> 16);
	}

	int operator()(int lo, int hi) noexcept
	{
		if (hi <= lo) return lo;
		return lo + static_cast<int>(Next() % static_cast<std::uint32_t>(hi - lo + 1));
	}
};

// ---- Geometry helpers ----

std::vector<Place> Rasterize_Way(std::vector<Place> const & way, bool closed)
{
	std::vector<Place> out;
	if (way.empty()) return out;

	auto add_seg = [&](Place a, Place b) {
		int x = a.X;
		int y = a.Y;
		int const dx = std::abs(b.X - a.X);
		int const dy = std::abs(b.Y - a.Y);
		int const sx = (a.X < b.X) ? 1 : -1;
		int const sy = (a.Y < b.Y) ? 1 : -1;
		int err = dx - dy;
		while (true) {
			if (out.empty() || !(out.back() == Place{x, y})) {
				out.push_back(Place{x, y});
			}
			if (x == b.X && y == b.Y) break;
			int const e2 = err * 2;
			if (e2 > -dy) {
				err -= dy;
				x += sx;
			}
			if (e2 < dx) {
				err += dx;
				y += sy;
			}
		}
	};

	if (way.size() == 1) {
		out.push_back(way[0]);
		return out;
	}
	for (std::size_t i = 0; i + 1 < way.size(); ++i) {
		add_seg(way[i], way[i + 1]);
	}
	if (closed && !(way.back() == way.front())) {
		add_seg(way.back(), way.front());
	}
	if (closed && out.size() > 1 && out.back() == out.front()) {
		out.pop_back();
	}
	return out;
}

// Even-odd point-in-polygon check at cell center (x + 0.5, y + 0.5) using exact integer arithmetic (2*x+1, 2*y+1).
bool Point_In_Polygon(std::vector<Place> const & poly, int x, int y) noexcept
{
	std::size_t n = poly.size();
	if (n >= 2 && poly.back() == poly.front()) --n;
	if (n < 3) return false;

	std::int64_t const px = static_cast<std::int64_t>(x) * 2 + 1;
	std::int64_t const py = static_cast<std::int64_t>(y) * 2 + 1;
	bool inside = false;
	for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
		std::int64_t const xi = static_cast<std::int64_t>(poly[i].X) * 2 + 1;
		std::int64_t const yi = static_cast<std::int64_t>(poly[i].Y) * 2 + 1;
		std::int64_t const xj = static_cast<std::int64_t>(poly[j].X) * 2 + 1;
		std::int64_t const yj = static_cast<std::int64_t>(poly[j].Y) * 2 + 1;
		bool const straddle = (yi > py) != (yj > py);
		if (!straddle) continue;
		// Compare px with x_intersect = xi + (py - yi) * (xj - xi) / (yj - yi).
		std::int64_t const dy = yj - yi;
		std::int64_t const lhs = (px - xi) * dy;
		std::int64_t const rhs = (py - yi) * (xj - xi);
		if ((dy > 0 && lhs < rhs) || (dy < 0 && lhs > rhs)) {
			inside = !inside;
		}
	}
	return inside;
}

std::vector<Place> Unique_Places(std::vector<Place> pts)
{
	std::sort(pts.begin(), pts.end(), [](Place a, Place b) {
		return a.Y != b.Y ? a.Y < b.Y : a.X < b.X;
	});
	pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
	return pts;
}

Plan Refuse(char const * why, std::vector<Place> shown)
{
	Plan p;
	p.Why = why;
	p.Shown = Unique_Places(std::move(shown));
	return p;
}

// ---- Whole standing cliff piece queries ----

struct StandingCliff {
	CliffPiece const * Piece = nullptr;
	int OX = 0, OY = 0;
	int BaseHeight = 0;
};

bool Inspect_Cliff_At(Land const & land, LandPlan::Book const & base, Book const & book, int x, int y, StandingCliff & out)
{
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr || !c->Present || c->Tile == MapLand::TILE_NONE) return false;
	CliffPiece const * const cp = book.Cliff_Of(c->Tile);
	if (cp == nullptr || cp->Width <= 0 || cp->Height <= 0) return false;
	int const sx = c->SubTile % cp->Width;
	int const sy = c->SubTile / cp->Width;
	SubShape const sub = Read_Sub(base, *c);
	out.Piece = cp;
	out.OX = x - sx;
	out.OY = y - sy;
	out.BaseHeight = c->Height - sub.Height;
	return true;
}

bool Compatible_Cliff_Set(CliffFamily const & fam, CliffPiece const & cp) noexcept
{
	if (cp.Drop != fam.Drop) return false;
	if (cp.SetNumber == fam.SetNumber || cp.SetNumber == fam.BackSetNumber) return true;
	// Allow full-height cliffs of the same drop (e.g. slope/crystal joining plain CliffSet, or WaterCliffs joining CliffSet).
	return true;
}

struct OpenEndInfo {
	Place At;
	Side Toward = Side::NORTH;
	Side HighSide = Side::NORTH;
	int BaseHeight = 0;
	int Slot = -1;
	int Group = -1;
};

std::vector<OpenEndInfo> Find_Open_Cliff_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	CliffFamily const & fam, Place around, int radius)
{
	std::vector<OpenEndInfo> out;
	int const x0 = std::max(1, around.X - radius);
	int const x1 = std::min(land.Extent() - 1, around.X + radius);
	int const y0 = std::max(1, around.Y - radius);
	int const y1 = std::min(land.Extent() - 1, around.Y + radius);

	std::unordered_set<std::uint64_t> seen_pieces;
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			StandingCliff sc;
			if (!Inspect_Cliff_At(land, base, book, x, y, sc)) continue;
			if (!Compatible_Cliff_Set(fam, *sc.Piece)) continue;

			std::uint64_t const pkey = (Pack_Place(sc.OX, sc.OY) ^ (static_cast<std::uint64_t>(sc.Piece->Tile) * 2654435761ull));
			if (!seen_pieces.insert(pkey).second) continue;

			for (int e = 0; e < sc.Piece->EndCount; ++e) {
				EdgePort const & ep = sc.Piece->Ends[e];
				int const px = sc.OX + ep.DX;
				int const py = sc.OY + ep.DY;
				if (!land.In_Bounds(px, py)) continue;
				if (std::abs(px - around.X) > radius || std::abs(py - around.Y) > radius) continue;

				int const nx = px + SIDE_DX[static_cast<int>(ep.Toward)];
				int const ny = py + SIDE_DY[static_cast<int>(ep.Toward)];
				bool connected = false;
				if (land.In_Bounds(nx, ny)) {
					StandingCliff nb;
					if (Inspect_Cliff_At(land, base, book, nx, ny, nb) && nb.BaseHeight == sc.BaseHeight && nb.Piece->Drop == sc.Piece->Drop) {
						connected = true;
					} else {
						// Also check diagonal neighbor for diagonal cliffs (CLIFF01/03/04, CLIFF19/20/21).
						int const dx = nx + SIDE_DX[static_cast<int>(Opposite_Side(ep.HighOrLand))];
						int const dy = ny + SIDE_DY[static_cast<int>(Opposite_Side(ep.HighOrLand))];
						if (land.In_Bounds(dx, dy) && Inspect_Cliff_At(land, base, book, dx, dy, nb)
							&& nb.BaseHeight == sc.BaseHeight && nb.Piece->Drop == sc.Piece->Drop) {
							connected = true;
						}
					}
				}
				if (!connected) {
					out.push_back(OpenEndInfo{Place{px, py}, ep.Toward, ep.HighOrLand, sc.BaseHeight, sc.Piece->Slot, sc.Piece->Group});
				}
			}
		}
	}
	return out;
}

// ---- Local padded box cliff solver ----

struct LocalBox {
	int X0 = 0, Y0 = 0;
	int W = 0, H = 0;

	bool In(int x, int y) const noexcept { return x >= X0 && y >= Y0 && x < X0 + W && y < Y0 + H; }
	int Idx(int x, int y) const noexcept { return (y - Y0) * W + (x - X0); }
};

struct PlacedCell {
	bool Written = false;
	std::int32_t Tile = MapLand::TILE_NONE;
	std::uint8_t SubTile = 0;
	int Height = 0;
	bool IsRim = false;
	bool IsFoot = false;
	int Slot = -1;
	int SetNumber = -1;
};

// Exact notch-filling rules from MapClass::Expand_High_Ground (map.cpp:8564-8635) / RMGHalfCliff::Fill_Notches.
std::uint8_t Compute_High_Mask(LocalBox const & box, std::vector<std::uint8_t> const & high, int x, int y) noexcept
{
	if (!box.In(x, y) || high[static_cast<std::size_t>(box.Idx(x, y))] != 0) return 0;
	auto is_hi = [&](int cx, int cy) -> bool {
		return box.In(cx, cy) && high[static_cast<std::size_t>(box.Idx(cx, cy))] != 0;
	};
	std::uint8_t m = 0;
	if (is_hi(x, y - 1))     m |= DIR_N;
	if (is_hi(x + 1, y - 1)) m |= DIR_NE;
	if (is_hi(x + 1, y))     m |= DIR_E;
	if (is_hi(x + 1, y + 1)) m |= DIR_SE;
	if (is_hi(x, y + 1))     m |= DIR_S;
	if (is_hi(x - 1, y + 1)) m |= DIR_SW;
	if (is_hi(x - 1, y))     m |= DIR_W;
	if (is_hi(x - 1, y - 1)) m |= DIR_NW;
	return m;
}

bool Fill_High_Notches(LocalBox const & box, std::vector<std::uint8_t> & high, int margin)
{
	auto has = [](std::uint8_t m, std::uint8_t all) { return (m & all) == all; };
	auto only = [](std::uint8_t m, std::uint8_t of, std::uint8_t want) { return (m & of) == want; };
	bool changed = true;
	int passes = 0;
	while (changed && passes < 64) {
		changed = false;
		++passes;
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				std::uint8_t const m = Compute_High_Mask(box, high, x, y);
				if (m == 0) continue;
				bool const fill = has(m, DIR_N | DIR_W | DIR_SW | DIR_NE)
					|| (has(m, DIR_W) && has(Compute_High_Mask(box, high, x + 1, y), DIR_E))
					|| (has(m, DIR_E) && has(Compute_High_Mask(box, high, x - 1, y), DIR_W))
					|| (has(m, DIR_S) && has(Compute_High_Mask(box, high, x, y - 1), DIR_N))
					|| (has(m, DIR_N) && has(Compute_High_Mask(box, high, x, y + 1), DIR_S))
					|| (has(m, DIR_SW | DIR_NE) && (!has(m, DIR_S | DIR_E) || (m & (DIR_N | DIR_NW | DIR_W)) != 0)
						&& (!has(m, DIR_N | DIR_W) || (m & (DIR_S | DIR_SE | DIR_E)) != 0))
					|| (has(m, DIR_NW | DIR_SE) && (!has(m, DIR_W | DIR_S) || (m & (DIR_N | DIR_E | DIR_NE)) != 0)
						&& (!has(m, DIR_N | DIR_E) || (m & (DIR_W | DIR_SW | DIR_S)) != 0))
					|| only(m, DIR_W | DIR_S | DIR_SE, DIR_W | DIR_SE)
					|| only(m, DIR_N | DIR_W | DIR_NE, DIR_W | DIR_NE)
					|| only(m, DIR_SW | DIR_S | DIR_E, DIR_SW | DIR_E)
					|| only(m, DIR_N | DIR_NW | DIR_E, DIR_NW | DIR_E)
					|| only(m, DIR_S | DIR_E | DIR_NE, DIR_S | DIR_NE)
					|| only(m, DIR_NW | DIR_W | DIR_S, DIR_NW | DIR_S)
					|| only(m, DIR_N | DIR_SE | DIR_E, DIR_N | DIR_SE)
					|| only(m, DIR_N | DIR_W | DIR_SW, DIR_N | DIR_SW)
					|| has(m, DIR_N | DIR_S) || has(m, DIR_W | DIR_E);
				if (!fill) continue;
				if (x < box.X0 + margin || y < box.Y0 + margin || x >= box.X0 + box.W - margin || y >= box.Y0 + box.H - margin) {
					return false;
				}
				high[static_cast<std::size_t>(box.Idx(x, y))] = 1;
				changed = true;
			}
		}
	}
	return true;
}

// Resolves the actual CliffPiece to stamp for a canonical slot (0..39) in the active CliffFamily.
CliffPiece const * Resolve_Family_Piece(Book const & book, CliffFamily const & fam, int canon_slot, SplitMix32 & rng)
{
	if (fam.IsCrystal) {
		if (canon_slot >= 4 && canon_slot <= 6) {
			if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, rng(0, 1))) return p;
		} else if (canon_slot >= 8 && canon_slot <= 10) {
			if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, 2)) return p;
		} else if (canon_slot >= 11 && canon_slot <= 13) {
			if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, 3)) return p;
		} else if (canon_slot >= 14 && canon_slot <= 16) {
			if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, 4 + rng(0, 1))) return p;
		}
		return Find_Cliff_Slot(book, fam.BackSetNumber, canon_slot);
	}
	if (fam.IsWaterCliff) {
		if (canon_slot < 22) {
			if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, canon_slot)) return p;
		}
		return Find_Cliff_Slot(book, fam.BackSetNumber, canon_slot);
	}
	if (CliffPiece const * p = Find_Cliff_Slot(book, fam.SetNumber, canon_slot)) return p;
	return Find_Cliff_Slot(book, fam.BackSetNumber, canon_slot);
}

// Checks whether a WaterCliffs joiner (WCliff23..28) applies at (x, y) where water cliff meets dry cliff or shore.
bool Is_Dry_Cliff_Or_Shore_At(Land const & land, Book const & book, int x, int y, int water_set_num) noexcept
{
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr || !c->Present || c->Tile == MapLand::TILE_NONE) return false;
	if (book.Shore_Of(c->Tile) != nullptr) return true;
	if (CliffPiece const * cp = book.Cliff_Of(c->Tile)) {
		return cp->SetNumber != water_set_num && !cp->WaterFoot;
	}
	return false;
}

bool Is_Water_Or_WCliff_At(Land const & land, LandPlan::Book const & base, Book const & book, int x, int y, int water_set_num) noexcept
{
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr || !c->Present || c->Tile == MapLand::TILE_NONE) return false;
	if (Is_Water_Tile(base, c->Tile)) return true;
	if (CliffPiece const * cp = book.Cliff_Of(c->Tile)) {
		return cp->SetNumber == water_set_num || cp->WaterFoot;
	}
	return false;
}

} // namespace

// ===========================================================================
// Public API: Build_Edge_Book
// ===========================================================================

bool Build_Edge_Book(LandPlan::Book const & base, Book & out, ArtProbe const & art)
{
	out.Cliffs.clear();
	out.Shores.clear();

	// ---- Cliffs ----
	if (TileSet const * const cs = base.Set("CliffSet")) {
		Add_Cliff_Family(base, *cs, -1, false, false, art, out.Cliffs);
	}

	TileSet const * hcs = base.Set("HalfCliffSet");
	if (hcs == nullptr) hcs = base.Set(HalfCliff::CLIFF_SET);
	if (hcs != nullptr) {
		Add_Cliff_Family(base, *hcs, -1, false, false, art, out.Cliffs);
	}

	if (TileSet const * const wc = base.Set("WaterCliffs")) {
		Add_Cliff_Family(base, *wc, -1, true, false, art, out.Cliffs);
	}

	if (TileSet const * const cc = base.Set("CrystalCliff")) {
		Add_Cliff_Family(base, *cc, -1, false, true, art, out.Cliffs);
	}

	if (TileSet const * const rw = base.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_RETAINING_WALLS].Set)) {
		Add_Cliff_Family(base, *rw, HalfCliff::FURTHER_RETAINING_WALLS, false, false, art, out.Cliffs);
	}

	for (int k = 1; k < HalfCliff::SLOPE_KINDS; ++k) {
		int const pair[2] = {HalfCliff::SLOPE_SETS[k].Full, HalfCliff::SLOPE_SETS[k].Half};
		for (int f : pair) {
			if (f < 0 || f >= HalfCliff::FURTHER_COUNT) continue;
			if (TileSet const * const ss = base.Set(HalfCliff::FURTHER_SETS[f].Set)) {
				Add_Cliff_Family(base, *ss, f, false, false, art, out.Cliffs);
			}
		}
	}

	// ---- Shores ----
	TileSet const * const shore_set = base.Set("ShorePieces");
	TileSet const * const water_set = base.Set("WaterSet");
	if (shore_set != nullptr) {
		Add_Shore_Family(base, *shore_set, -1, true, art, out.Shores);
	}

	TileSet const * const dry_shore = base.Set("DryShoreSet");
	TileSet const * const dry_river = base.Set("DryRiverSet");
	if (shore_set != nullptr && water_set != nullptr && dry_shore != nullptr && dry_river != nullptr) {
		RMGCoast::TileSet const s{shore_set->First, shore_set->Count};
		RMGCoast::TileSet const w{water_set->First, water_set->Count};
		RMGCoast::TileSet const b{dry_shore->First, dry_shore->Count};
		RMGCoast::TileSet const d{dry_river->First, dry_river->Count};
		if (RMGCoast::Is_Dry_Pair(s, w, b, d)) {
			Add_Shore_Family(base, *dry_shore, -1, false, art, out.Shores);
		}
	}

	if (TileSet const * const sw = base.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_WALLS].Set)) {
		Add_Shore_Family(base, *sw, HalfCliff::FURTHER_SEA_WALLS, true, art, out.Shores);
	}
	if (TileSet const * const sp = base.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_PATHS].Set)) {
		Add_Shore_Family(base, *sp, HalfCliff::FURTHER_SEA_PATHS, true, art, out.Shores);
	}

	if (Has_Real_Ice_Shore(base)) {
		if (TileSet const * const is = base.Set("IceShoreSet")) {
			Add_Ice_Shore_Family(base, *is, out.Shores);
		}
	}

	return !out.Cliffs.empty() || !out.Shores.empty();
}

// ===========================================================================
// Public API: Cliff_Choices
// ===========================================================================

std::vector<Choice> Cliff_Choices(LandPlan::Book const & base, Book const & book)
{
	std::vector<Choice> out;
	for (CliffFamily const & fam : Gather_Cliff_Families(base, book)) {
		int const pref = fam.IsCrystal ? 0 : 4;
		out.push_back(Choice{fam.ChoiceId, fam.Name, First_Card_Tile(book, fam.SetNumber, pref), -1, false});
	}
	return out;
}

// ===========================================================================
// Public API: Cliff_Open_Ends
// ===========================================================================

std::vector<Place> Cliff_Open_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	int choice, Place around, int radius)
{
	CliffFamily fam;
	if (!Find_Cliff_Family(base, book, choice, fam) || radius < 0) return {};
	std::vector<OpenEndInfo> const ends = Find_Open_Cliff_Ends(land, base, book, fam, around, radius);
	std::vector<Place> pts;
	pts.reserve(ends.size());
	for (OpenEndInfo const & e : ends) pts.push_back(e.At);
	return Unique_Places(std::move(pts));
}

// ===========================================================================
// Public API: Clear_Cliff
// ===========================================================================

Plan Clear_Cliff(Land const & land, LandPlan::Book const & base, Book const & book, Place at,
	std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		return Refuse("That is outside the map.", {});
	}
	StandingCliff sc;
	if (!Inspect_Cliff_At(land, base, book, at.X, at.Y, sc)) {
		return Refuse("There is no cliff here.", {at});
	}

	std::vector<Place> cells;
	std::vector<std::uint8_t> subs;
	for (int py = 0; py < sc.Piece->Height; ++py) {
		for (int px = 0; px < sc.Piece->Width; ++px) {
			int const sub = py * sc.Piece->Width + px;
			if (((sc.Piece->PresentMask >> sub) & 1u) == 0) continue;
			int const cx = sc.OX + px;
			int const cy = sc.OY + py;
			MapLand::Cell const * const c = land.Get(cx, cy);
			if (c == nullptr || !c->Present) continue;
			if (c->Tile == sc.Piece->Tile && c->SubTile == sub) {
				cells.push_back(Place{cx, cy});
				subs.push_back(static_cast<std::uint8_t>(sub));
			}
		}
	}
	if (cells.empty()) {
		return Refuse("There is no cliff here.", {at});
	}

	StandingIndex const sidx(standing);
	for (Place const & p : cells) {
		if (Has_Tube_At(land, p)) return Refuse("A tunnel is in the way.", cells);
		MapLand::Cell const * const c = land.Get(p.X, p.Y);
		if (c != nullptr) {
			if (char const * const ov = Overlay_Block_Reason(c->Overlay)) {
				return Refuse(ov, cells);
			}
		}
		if (StandKind const sk = sidx.At(p.X, p.Y); sk != StandKind::NONE) {
			return Refuse(Stand_Reason(sk), cells);
		}
	}

	int const clear_tile = Clear_Tile_Id(base);
	int const water_tile = Water_1x1_Tile(base, sc.OX + sc.OY);

	Plan plan;
	plan.Shown = Unique_Places(cells);
	for (std::size_t i = 0; i < cells.size(); ++i) {
		Place const p = cells[i];
		int const sub = subs[i];
		MapLand::Cell const * const before = land.Get(p.X, p.Y);
		if (before == nullptr) continue;

		MapLand::Cell after = *before;
		after.Present = true;
		after.SubTile = 0;

		bool const is_low = ((sc.Piece->LowMask >> sub) & 1u) != 0;
		bool use_water = false;
		if (sc.Piece->WaterFoot && is_low && !sc.Piece->Joiner && water_tile >= 0) {
			// Restore water at the foot only when real water/water-cliff borders this foot cell.
			for (int d = 0; d < 4; ++d) {
				int const nx = p.X + SIDE_DX[d];
				int const ny = p.Y + SIDE_DY[d];
				MapLand::Cell const * const nb = land.Get(nx, ny);
				if (nb != nullptr && nb->Present && nb->Height == sc.BaseHeight) {
					if (Is_Water_Tile(base, nb->Tile)) {
						use_water = true;
						break;
					}
					if (CliffPiece const * ncp = book.Cliff_Of(nb->Tile)) {
						if (ncp->WaterFoot && nb->Tile != sc.Piece->Tile) {
							use_water = true;
							break;
						}
					}
				}
			}
		}

		after.Tile = use_water ? water_tile : clear_tile;
		after.Height = static_cast<std::int8_t>(std::clamp(is_low ? sc.BaseHeight : (sc.BaseHeight + sc.Piece->Drop), 0, MAX_HEIGHT));
		if (use_water && Is_Tiberium_Overlay(after.Overlay)) {
			after.Overlay = MapLand::OVERLAY_NONE;
			after.OverlayData = 0;
		}
		if (!(after == *before)) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *before, after});
		}
	}
	return plan;
}

// ===========================================================================
// Public API: Cliff
// ===========================================================================

Plan Cliff(Land const & land, LandPlan::Book const & base, Book const & book, int choice,
	std::vector<Place> const & way, CliffOptions const & opts, std::vector<Standing> const & standing)
{
	if (way.empty()) {
		return Refuse("Click on the map to start a cliff.", {});
	}
	CliffFamily fam;
	if (!Find_Cliff_Family(base, book, choice, fam) || fam.Drop <= 0) {
		return Refuse("This cliff type is not available here.", way);
	}

	std::vector<Place> in_bounds_way;
	for (Place const & p : way) {
		if (!land.In_Bounds(p.X, p.Y)) {
			return Refuse("That goes past the edge of the map.", in_bounds_way.empty() ? std::vector<Place>{way[0]} : in_bounds_way);
		}
		in_bounds_way.push_back(p);
	}

	bool const closed = opts.CloseRing || (way.size() >= 3 && way.front() == way.back());
	std::vector<Place> contour = Rasterize_Way(way, closed);
	if (contour.empty()) {
		return Refuse("Click on the map to start a cliff.", way);
	}
	for (Place const & p : contour) {
		if (!land.In_Bounds(p.X, p.Y)) {
			return Refuse("That goes past the edge of the map.", contour);
		}
	}

	// Build local padded box (never copy the whole map).
	int min_x = contour[0].X, max_x = contour[0].X;
	int min_y = contour[0].Y, max_y = contour[0].Y;
	for (Place const & p : contour) {
		min_x = std::min(min_x, p.X);
		max_x = std::max(max_x, p.X);
		min_y = std::min(min_y, p.Y);
		max_y = std::max(max_y, p.Y);
	}
	constexpr int PAD = 6;
	LocalBox box;
	box.X0 = std::max(1, min_x - PAD);
	box.Y0 = std::max(1, min_y - PAD);
	int const x1 = std::min(land.Extent() - 1, max_x + PAD);
	int const y1 = std::min(land.Extent() - 1, max_y + PAD);
	box.W = x1 - box.X0 + 1;
	box.H = y1 - box.Y0 + 1;
	if (box.W <= 0 || box.H <= 0) {
		return Refuse("Not enough room for a cliff here.", contour);
	}

	int const drop = fam.Drop;
	int const grid_n = box.W * box.H;
	std::vector<std::uint8_t> on_contour(static_cast<std::size_t>(grid_n), 0);
	for (Place const & p : contour) {
		on_contour[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
	}

	// Mark existing standing cliffs in the local box.
	std::vector<std::uint8_t> standing_cliff(static_cast<std::size_t>(grid_n), 0);
	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			MapLand::Cell const * const c = land.Get(x, y);
			if (c != nullptr && c->Present && book.Cliff_Of(c->Tile) != nullptr) {
				standing_cliff[static_cast<std::size_t>(box.Idx(x, y))] = 1;
			}
		}
	}

	std::vector<std::uint8_t> high(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> interior_mask(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> target_mask(static_cast<std::size_t>(grid_n), 0);
	int base_h = 0;
	int high_h = drop;
	bool is_pit = false;
	bool has_existing_step = false;
	std::vector<OpenEndInfo> joined_ends;

	if (closed) {
		// Classify strictly interior cells using exact integer point-in-polygon.
		int interior_count = 0;
		for (int y = min_y; y <= max_y; ++y) {
			for (int x = min_x; x <= max_x; ++x) {
				if (!land.In_Bounds(x, y)) continue;
				if (on_contour[static_cast<std::size_t>(box.Idx(x, y))]) continue;
				if (Point_In_Polygon(way, x, y)) {
					interior_mask[static_cast<std::size_t>(box.Idx(x, y))] = 1;
					++interior_count;
				}
			}
		}
		if (interior_count == 0) {
			return Refuse("Draw a wider loop for a cliff ring.", contour);
		}

		// Sample reference ground height from the exterior immediately around the ring.
		std::array<int, MAX_HEIGHT + 1> hist{};
		int best_h = -1;
		int best_cnt = 0;
		for (Place const & p : contour) {
			for (int d = 0; d < 4; ++d) {
				int const nx = p.X + SIDE_DX[d];
				int const ny = p.Y + SIDE_DY[d];
				if (!box.In(nx, ny) || !land.In_Bounds(nx, ny)) continue;
				int const ni = box.Idx(nx, ny);
				if (on_contour[static_cast<std::size_t>(ni)] || interior_mask[static_cast<std::size_t>(ni)]) continue;
				MapLand::Cell const * const c = land.Get(nx, ny);
				if (c == nullptr || !c->Present) continue;
				int const h = std::clamp(static_cast<int>(c->Height), 0, MAX_HEIGHT);
				if (++hist[static_cast<std::size_t>(h)] > best_cnt) {
					best_cnt = hist[static_cast<std::size_t>(h)];
					best_h = h;
				}
			}
		}
		if (best_h < 0) {
			MapLand::Cell const * const c0 = land.Get(contour[0].X, contour[0].Y);
			best_h = (c0 != nullptr && c0->Present) ? std::clamp(static_cast<int>(c0->Height), 0, MAX_HEIGHT) : 0;
		}

		is_pit = opts.FlipSide;
		if (!is_pit) {
			// Plateau: exterior at base_h, interior raised to base_h + drop.
			base_h = best_h;
			high_h = base_h + drop;
			if (high_h > MAX_HEIGHT) {
				std::vector<Place> shown = contour;
				for (int y = min_y; y <= max_y; ++y)
					for (int x = min_x; x <= max_x; ++x)
						if (interior_mask[static_cast<std::size_t>(box.Idx(x, y))]) shown.push_back(Place{x, y});
				return Refuse("Ground cannot go higher than level 12.", std::move(shown));
			}
			for (int i = 0; i < grid_n; ++i) {
				high[static_cast<std::size_t>(i)] = interior_mask[static_cast<std::size_t>(i)];
			}
			if (!Fill_High_Notches(box, high, 2)) {
				return Refuse("Not enough room for a cliff here.", contour);
			}
		} else {
			// Pit/basin: exterior at high_h, interior lowered to high_h - drop.
			high_h = best_h;
			base_h = high_h - drop;
			if (base_h < 0) {
				std::vector<Place> shown = contour;
				for (int y = min_y; y <= max_y; ++y)
					for (int x = min_x; x <= max_x; ++x)
						if (interior_mask[static_cast<std::size_t>(box.Idx(x, y))]) shown.push_back(Place{x, y});
				return Refuse("Ground is too low to dig a pit here.", std::move(shown));
			}
			for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
				for (int x = box.X0; x < box.X0 + box.W; ++x) {
					int const idx = box.Idx(x, y);
					if (!interior_mask[static_cast<std::size_t>(idx)] && !on_contour[static_cast<std::size_t>(idx)]) {
						high[static_cast<std::size_t>(idx)] = 1;
					}
				}
			}
			if (!Fill_High_Notches(box, high, 1)) {
				return Refuse("Not enough room for a cliff here.", contour);
			}
			// Ensure pit still has low interior room after notch-filling.
			int remaining_low = 0;
			for (int i = 0; i < grid_n; ++i) {
				if (interior_mask[static_cast<std::size_t>(i)] && high[static_cast<std::size_t>(i)] == 0) {
					++remaining_low;
				}
			}
			if (remaining_low == 0) {
				return Refuse("Draw a wider loop for a pit.", contour);
			}
		}

		// Target cells to wall: every non-high cell adjacent to high inside the box.
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (Compute_High_Mask(box, high, x, y) != 0) {
					target_mask[static_cast<std::size_t>(box.Idx(x, y))] = 1;
				}
			}
		}
	} else {
		// ---- Open contour ----
		// 1. Look for existing open cliff ends pointing directly into way.front() / way.back().
		auto probe_end = [&](Place p) {
			std::vector<OpenEndInfo> const ends = Find_Open_Cliff_Ends(land, base, book, fam, p, 2);
			for (OpenEndInfo const & e : ends) {
				if (e.At == p) {
					joined_ends.push_back(e);
					return;
				}
				int const nx = e.At.X + SIDE_DX[static_cast<int>(e.Toward)];
				int const ny = e.At.Y + SIDE_DY[static_cast<int>(e.Toward)];
				if (nx == p.X && ny == p.Y) {
					joined_ends.push_back(e);
					return;
				}
			}
		};
		probe_end(contour.front());
		if (contour.size() > 1) probe_end(contour.back());

		// If the user started/ended ON a standing cliff's open-end cell itself, skip overwriting that standing cell
		// when there are remaining contour cells to lay beside it.
		std::vector<Place> active_contour;
		active_contour.reserve(contour.size());
		for (std::size_t i = 0; i < contour.size(); ++i) {
			Place const p = contour[i];
			bool const is_endpoint = (i == 0 || i + 1 == contour.size());
			if (is_endpoint && contour.size() > 1 && standing_cliff[static_cast<std::size_t>(box.Idx(p.X, p.Y))] != 0) {
				bool matched = false;
				for (OpenEndInfo const & e : joined_ends) {
					if (e.At == p) { matched = true; break; }
				}
				if (matched) continue;
			}
			active_contour.push_back(p);
		}
		if (active_contour.empty()) {
			return Refuse("Extend the cliff from the open end.", contour);
		}
		contour = std::move(active_contour);
		std::fill(on_contour.begin(), on_contour.end(), static_cast<std::uint8_t>(0));
		for (Place const & p : contour) {
			on_contour[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
		}

		// Helper: effective top height of a cell (accounts for 1x1 ramp tiles meeting a cliff rim).
		auto cell_top_height = [&](MapLand::Cell const & c) -> int {
			SubShape const sub = Read_Sub(base, c);
			int h = static_cast<int>(c.Height);
			if (sub.Ramp > 0 && sub.Ramp < RampCorners::COUNT) {
				int mx = 0;
				for (int k = 0; k < 4; ++k) mx = std::max(mx, static_cast<int>(RampCorners::Levels[sub.Ramp][k]));
				h += mx;
			}
			return h;
		};

		// 2. Detect existing height step across the contour (scoring all candidate (h, h + drop) pairs).
		int min_seen = 99, max_seen = -99;
		for (Place const & p : contour) {
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const nx = p.X + dx;
					int const ny = p.Y + dy;
					if (!land.In_Bounds(nx, ny)) continue;
					if (box.In(nx, ny) && standing_cliff[static_cast<std::size_t>(box.Idx(nx, ny))]) continue;
					MapLand::Cell const * const c = land.Get(nx, ny);
					if (c == nullptr || !c->Present) continue;
					min_seen = std::min(min_seen, static_cast<int>(c->Height));
					max_seen = std::max(max_seen, cell_top_height(*c));
				}
			}
		}

		int best_pair_h = -1;
		int best_pair_score = 0;
		if (max_seen - min_seen >= drop && max_seen >= drop) {
			for (int h = std::max(0, min_seen); h + drop <= std::min(MAX_HEIGHT, max_seen); ++h) {
				int cnt_lo = 0, cnt_hi = 0, cnt_rim = 0;
				for (Place const & p : contour) {
					if (MapLand::Cell const * cp_c = land.Get(p.X, p.Y); cp_c != nullptr && cp_c->Present && cp_c->Height == h + drop) {
						++cnt_rim;
					}
					for (int dy = -1; dy <= 1; ++dy) {
						for (int dx = -1; dx <= 1; ++dx) {
							if (dx == 0 && dy == 0) continue;
							int const nx = p.X + dx;
							int const ny = p.Y + dy;
							if (!land.In_Bounds(nx, ny)) continue;
							int const ni = box.In(nx, ny) ? box.Idx(nx, ny) : -1;
							if (ni >= 0 && on_contour[static_cast<std::size_t>(ni)]) continue;
							MapLand::Cell const * const c = land.Get(nx, ny);
							if (c == nullptr || !c->Present) continue;
							bool const is_card = (dx == 0 || dy == 0);
							bool const is_cliff_cell = (ni >= 0 && standing_cliff[static_cast<std::size_t>(ni)] != 0);
							// Low foot of a standing cliff (or any non-cliff cell) at height h counts as low ground.
							if (c->Height == h) {
								if (!is_cliff_cell) {
									cnt_lo += is_card ? 2 : 1;
								} else if (CliffPiece const * scp = book.Cliff_Of(c->Tile)) {
									if (c->SubTile < 32 && ((scp->LowMask >> c->SubTile) & 1u) != 0) {
										cnt_lo += is_card ? 2 : 1;
									}
								}
							}
							if (is_card && !is_cliff_cell && !Is_Cliff_Ramp_Or_Wall(base, c->Tile)
								&& cell_top_height(*c) == h + drop && c->Height <= h + drop) {
								cnt_hi += 2;
							}
						}
					}
				}
				if (cnt_lo > 0 && cnt_hi > 0) {
					int score = std::min(cnt_lo, cnt_hi) * 4 + cnt_lo + cnt_hi + cnt_rim * 16;
					for (OpenEndInfo const & e : joined_ends) {
						if (e.BaseHeight == h) score += 24;
					}
					if (score > best_pair_score) {
						best_pair_score = score;
						best_pair_h = h;
					}
				}
			}
		}

		if (best_pair_h >= 0) {
			base_h = best_pair_h;
			high_h = base_h + drop;
			has_existing_step = true;
		} else if (!joined_ends.empty()) {
			base_h = joined_ends[0].BaseHeight;
			high_h = base_h + drop;
			if (max_seen >= high_h && min_seen <= base_h) {
				has_existing_step = true;
			}
		} else {
			MapLand::Cell const * const c0 = land.Get(contour[0].X, contour[0].Y);
			base_h = (c0 != nullptr && c0->Present) ? std::clamp(static_cast<int>(c0->Height), 0, MAX_HEIGHT) : 0;
			high_h = base_h + drop;
		}
		if (base_h < 0 || high_h > MAX_HEIGHT) {
			return Refuse("Ground cannot go higher than level 12.", contour);
		}

		// 3. Build local High grid.
		if (has_existing_step) {
			for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
				for (int x = box.X0; x < box.X0 + box.W; ++x) {
					if (!land.In_Bounds(x, y)) continue;
					int const idx = box.Idx(x, y);
					if (on_contour[static_cast<std::size_t>(idx)]) continue;
					MapLand::Cell const * const c = land.Get(x, y);
					if (c == nullptr || !c->Present) continue;
					if (Is_Cliff_Ramp_Or_Wall(base, c->Tile)) continue;
					if (standing_cliff[static_cast<std::size_t>(idx)] != 0) {
						// An upper-tier cliff's low foot (BaseHeight >= high_h) sits on this tier's plateau!
						StandingCliff sc;
						if (Inspect_Cliff_At(land, base, book, x, y, sc) && sc.BaseHeight >= high_h) {
							high[static_cast<std::size_t>(idx)] = 1;
						}
						continue;
					}
					if (cell_top_height(*c) >= high_h) {
						high[static_cast<std::size_t>(idx)] = 1;
					}
				}
			}
			// Extrapolate High across the diamond map edge (!land.In_Bounds) ONLY on the high side of contour cells
			// (never along the contour's own continuation axis!).
			for (Place const & p : contour) {
				// Find which cardinal side of contour already has in-bounds high ground nearby.
				int hi_votes[4] = {};
				for (Place const & q : contour) {
					for (int d = 0; d < 4; ++d) {
						int const qx = q.X + SIDE_DX[d];
						int const qy = q.Y + SIDE_DY[d];
						if (!box.In(qx, qy) || !land.In_Bounds(qx, qy)) continue;
						int const qi = box.Idx(qx, qy);
						if (on_contour[static_cast<std::size_t>(qi)] || standing_cliff[static_cast<std::size_t>(qi)]) continue;
						if (high[static_cast<std::size_t>(qi)] != 0) ++hi_votes[d];
					}
				}
				for (int d = 0; d < 4; ++d) {
					if (hi_votes[d] == 0) continue;
					int const nx = p.X + SIDE_DX[d];
					int const ny = p.Y + SIDE_DY[d];
					if (box.In(nx, ny) && !land.In_Bounds(nx, ny)) {
						high[static_cast<std::size_t>(box.Idx(nx, ny))] = 1;
					}
				}
			}
		} else {
			// Flat ground (either free-standing open stretch or extending an open end onto flat ground).
			// Determine virtual high side for each contour cell from walking tangent (left = default, right = FlipSide),
			// aligned with any joined open end's HighSide!
			bool flip = opts.FlipSide;
			if (!joined_ends.empty()) {
				// Align virtual side with joined_ends[0].HighSide.
				int tx = 1, ty = 0;
				if (contour.size() >= 2) {
					tx = contour[1].X - contour[0].X;
					ty = contour[1].Y - contour[0].Y;
				} else {
					tx = SIDE_DX[static_cast<int>(joined_ends[0].Toward)];
					ty = SIDE_DY[static_cast<int>(joined_ends[0].Toward)];
				}
				// Left of (tx, ty) in screen coords (+X east, +Y south) is (ty, -tx).
				int const lx = ty;
				int const ly = -tx;
				int const hx = SIDE_DX[static_cast<int>(joined_ends[0].HighSide)];
				int const hy = SIDE_DY[static_cast<int>(joined_ends[0].HighSide)];
				if (lx * hx + ly * hy < 0) flip = true;
				else if (lx * hx + ly * hy > 0) flip = false;
			}

			// Mark virtual high cells on one side of the contour (never on the contour itself).
			for (std::size_t i = 0; i < contour.size(); ++i) {
				Place const p = contour[i];
				int tx = 1, ty = 0;
				if (contour.size() >= 2) {
					if (i == 0) {
						tx = contour[1].X - p.X;
						ty = contour[1].Y - p.Y;
					} else if (i + 1 == contour.size()) {
						tx = p.X - contour[i - 1].X;
						ty = p.Y - contour[i - 1].Y;
					} else {
						tx = contour[i + 1].X - contour[i - 1].X;
						ty = contour[i + 1].Y - contour[i - 1].Y;
					}
				} else if (!joined_ends.empty()) {
					tx = SIDE_DX[static_cast<int>(joined_ends[0].Toward)];
					ty = SIDE_DY[static_cast<int>(joined_ends[0].Toward)];
				}
				// Normal pointing to LEFT of tangent: (ty, -tx); RIGHT if flipped: (-ty, tx).
				int nx = flip ? -ty : ty;
				int ny = flip ? tx : -tx;
				if (nx == 0 && ny == 0) { nx = 0; ny = flip ? 1 : -1; }
				int const sx = (nx > 0) ? 1 : (nx < 0 ? -1 : 0);
				int const sy = (ny > 0) ? 1 : (ny < 0 ? -1 : 0);
				// Mark cardinal/diagonal high neighbors on the chosen side.
				auto mark_hi = [&](int hx, int hy) {
					if (!box.In(hx, hy)) return;
					int const hi = box.Idx(hx, hy);
					if (!on_contour[static_cast<std::size_t>(hi)] && !standing_cliff[static_cast<std::size_t>(hi)]) {
						high[static_cast<std::size_t>(hi)] = 1;
					}
				};
				if (sx != 0 && sy != 0) {
					mark_hi(p.X + sx, p.Y);
					mark_hi(p.X, p.Y + sy);
					mark_hi(p.X + sx, p.Y + sy);
				} else {
					mark_hi(p.X + sx, p.Y + sy);
					// Also mark side-diagonals along straight segments so corners/ends see continuous high ground.
					if (sx == 0) {
						mark_hi(p.X - 1, p.Y + sy);
						mark_hi(p.X + 1, p.Y + sy);
					} else {
						mark_hi(p.X + sx, p.Y - 1);
						mark_hi(p.X + sx, p.Y + 1);
					}
				}
			}
		}

		// Target cells to wall: contour cells themselves (plus any adjacent cleared low-only corner cell if needed).
		for (Place const & p : contour) {
			target_mask[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
		}
	}

	// ---- Place cliff pieces cleanly across target_mask ----
	std::vector<PlacedCell> placed(static_cast<std::size_t>(grid_n));
	SplitMix32 rng(static_cast<std::uint32_t>(opts.Variant * 2654435761u) ^ static_cast<std::uint32_t>(contour[0].X * 73856093u)
		^ static_cast<std::uint32_t>(contour[0].Y * 19349663u));

	RMGCliffTile::HistoryPicker straight_pick[4];
	RMGCliffTile::HistoryPicker in_nw_pick, out_nw_pick, out_se_pick, cliff01_pick, cliff21_pick;

	// Seed HistoryPicker from joined standing cliff ends so adjacent repeats are prevented across joins too.
	for (OpenEndInfo const & e : joined_ends) {
		int const s1 = e.Slot + 1;
		if (s1 >= 5 && s1 <= 8) straight_pick[0].Seed_Contour(s1, -1, s1 == 8 ? 1 : 2, s1 == 8 ? 0 : 1);
		else if (s1 >= 15 && s1 <= 18) straight_pick[3].Seed_Contour(s1, -1, s1 == 18 ? 1 : 2, s1 == 18 ? 0 : 1);
		else if (s1 >= 23 && s1 <= 26) straight_pick[2].Seed_Contour(s1, -1, s1 == 26 ? 1 : 2, s1 == 26 ? 0 : 1);
		else if (s1 >= 35 && s1 <= 38) straight_pick[1].Seed_Contour(s1, -1, s1 == 38 ? 1 : 2, s1 == 38 ? 0 : 1);
	}

	auto is_target_free = [&](int x, int y) -> bool {
		if (!box.In(x, y) || !land.In_Bounds(x, y)) return false;
		int const i = box.Idx(x, y);
		return target_mask[static_cast<std::size_t>(i)] != 0 && !placed[static_cast<std::size_t>(i)].Written
			&& standing_cliff[static_cast<std::size_t>(i)] == 0;
	};

	auto is_foot_free = [&](int x, int y) -> bool {
		if (!box.In(x, y) || !land.In_Bounds(x, y)) return false;
		int const i = box.Idx(x, y);
		if (high[static_cast<std::size_t>(i)] != 0) return false;
		if (placed[static_cast<std::size_t>(i)].Written) return false;
		if (standing_cliff[static_cast<std::size_t>(i)] != 0) return false;
		if (target_mask[static_cast<std::size_t>(i)] != 0) {
			// A target cell with only DIR_NW (foot corner) or no rim need can accept a foot, otherwise wait.
			std::uint8_t const m = Compute_High_Mask(box, high, x, y);
			if (m != 0 && m != DIR_NW) return false;
		}
		return true;
	};

	auto is_low_open_at = [&](int x, int y) -> bool {
		if (!box.In(x, y) || !land.In_Bounds(x, y)) return false;
		int const i = box.Idx(x, y);
		if (high[static_cast<std::size_t>(i)] != 0) return false;
		if (target_mask[static_cast<std::size_t>(i)] != 0) {
			std::uint8_t const m = Compute_High_Mask(box, high, x, y);
			if (m != 0 && m != DIR_NW) return false;
		}
		if (standing_cliff[static_cast<std::size_t>(i)] != 0) {
			// Standing cliff rim at high_h is NOT low ground; standing low foot is low.
			MapLand::Cell const * const c = land.Get(x, y);
			return c != nullptr && c->Height < high_h;
		}
		return true;
	};

	auto stamp_piece = [&](CliffPiece const * cp, int ox, int oy) -> bool {
		if (cp == nullptr) return false;
		// Verify every present subtile fits in bounds and does not collide with already-written or standing cliff cells.
		for (int py = 0; py < cp->Height; ++py) {
			for (int px = 0; px < cp->Width; ++px) {
				int const sub = py * cp->Width + px;
				if (((cp->PresentMask >> sub) & 1u) == 0) continue;
				int const cx = ox + px;
				int const cy = oy + py;
				if (!box.In(cx, cy) || !land.In_Bounds(cx, cy)) return false;
				int const ci = box.Idx(cx, cy);
				if (placed[static_cast<std::size_t>(ci)].Written) return false;
				if (standing_cliff[static_cast<std::size_t>(ci)] != 0) return false;
				if (high[static_cast<std::size_t>(ci)] != 0) return false;
			}
		}
		for (int py = 0; py < cp->Height; ++py) {
			for (int px = 0; px < cp->Width; ++px) {
				int const sub = py * cp->Width + px;
				if (((cp->PresentMask >> sub) & 1u) == 0) continue;
				int const cx = ox + px;
				int const cy = oy + py;
				int const ci = box.Idx(cx, cy);
				bool const is_hi = ((cp->HighMask >> sub) & 1u) != 0;
				bool const is_lo = ((cp->LowMask >> sub) & 1u) != 0;
				placed[static_cast<std::size_t>(ci)] = PlacedCell{
					true,
					cp->Tile,
					static_cast<std::uint8_t>(sub),
					is_hi ? high_h : base_h,
					is_hi,
					is_lo,
					cp->Slot,
					cp->SetNumber
				};
			}
		}
		return true;
	};

	// Pass 0 (WaterCliffs only): detect explicit WCliff24..27 low-foot joiner cells on open contours.
	if (fam.IsWaterCliff && !closed) {
		for (Place const & p : contour) {
			int const x = p.X, y = p.Y;
			if (!is_target_free(x, y)) continue;
			MapLand::Cell const * const lc = land.Get(x, y);
			if (lc != nullptr && lc->Present && lc->Height >= high_h) continue;
			std::uint8_t const m = Compute_High_Mask(box, high, x, y);
			if ((m & (DIR_N | DIR_E | DIR_S | DIR_W)) != 0) continue;
			// A low-foot contour cell (no cardinal high neighbor) between WaterCliffs and dry cliff/shore is WCliff24..27.
			bool const dry_e = Is_Dry_Cliff_Or_Shore_At(land, book, x + 1, y, fam.SetNumber)
				|| Is_Dry_Cliff_Or_Shore_At(land, book, x + 1, y + 1, fam.SetNumber);
			bool const dry_w = Is_Dry_Cliff_Or_Shore_At(land, book, x - 1, y, fam.SetNumber)
				|| Is_Dry_Cliff_Or_Shore_At(land, book, x - 1, y + 1, fam.SetNumber);
			bool const dry_s = Is_Dry_Cliff_Or_Shore_At(land, book, x, y + 1, fam.SetNumber)
				|| Is_Dry_Cliff_Or_Shore_At(land, book, x + 1, y + 1, fam.SetNumber);
			bool const dry_n = Is_Dry_Cliff_Or_Shore_At(land, book, x, y - 1, fam.SetNumber)
				|| Is_Dry_Cliff_Or_Shore_At(land, book, x + 1, y - 1, fam.SetNumber);
			bool const wc_w = Is_Water_Or_WCliff_At(land, base, book, x - 1, y, fam.SetNumber)
				|| Is_Water_Or_WCliff_At(land, base, book, x - 1, y + 1, fam.SetNumber);
			bool const wc_e = Is_Water_Or_WCliff_At(land, base, book, x + 1, y, fam.SetNumber)
				|| Is_Water_Or_WCliff_At(land, base, book, x + 1, y + 1, fam.SetNumber);
			bool const wc_n = Is_Water_Or_WCliff_At(land, base, book, x, y - 1, fam.SetNumber)
				|| Is_Water_Or_WCliff_At(land, base, book, x + 1, y - 1, fam.SetNumber);
			bool const wc_s = Is_Water_Or_WCliff_At(land, base, book, x, y + 1, fam.SetNumber)
				|| Is_Water_Or_WCliff_At(land, base, book, x + 1, y + 1, fam.SetNumber);

			int jslot = -1;
			if (wc_w && dry_e && is_foot_free(x, y + 1)) jslot = 23;		// WCliff24 (1x2)
			else if (dry_w && wc_e && is_foot_free(x, y + 1)) jslot = 26;	// WCliff27 (1x2)
			else if (wc_n && dry_s && is_foot_free(x + 1, y)) jslot = 24;	// WCliff25 (2x1)
			else if (dry_n && wc_s && is_foot_free(x + 1, y)) jslot = 25;	// WCliff26 (2x1)
			if (jslot >= 0) {
				stamp_piece(Find_Cliff_Slot(book, fam.SetNumber, jslot), x, y);
			}
		}
	}

	// Pass 1: Diagonal 2x3 (CLIFF01/03/04 / WCliff23) and 3x2 (CLIFF19/20/21 / WCliff28), plus SE back 2x2 (CLIFF27/31).
	for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
		for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
			if (!is_target_free(x, y)) continue;
			std::uint8_t const m = Compute_High_Mask(box, high, x, y);
			if (m == 0) continue;

			// Check 2x3 diagonal CLIFF01/03/04 (or WCliff23 joiner):
			// (x, y) rim, (x+1, y) HIGH, (x, y+1) free foot, (x+1, y+1) rim, (x+1, y+2) free foot.
			bool const diag01_shape = box.In(x + 1, y + 2)
				&& high[static_cast<std::size_t>(box.Idx(x + 1, y))] != 0
				&& is_target_free(x + 1, y + 1)
				&& is_foot_free(x, y + 1)
				&& is_foot_free(x + 1, y + 2);
			if (diag01_shape) {
				std::uint8_t const m2 = Compute_High_Mask(box, high, x + 1, y + 1);
				bool const m1_ok = ((m & DIR_E) != 0 && (m & (DIR_S | DIR_W)) == 0);
				bool const m2_ok = ((m2 & DIR_N) != 0 && (m2 & (DIR_S | DIR_W)) == 0);
				if (m1_ok && m2_ok) {
					bool use_w23 = fam.IsWaterCliff && is_foot_free(x, y + 2)
						&& (Is_Dry_Cliff_Or_Shore_At(land, book, x - 1, y + 1, fam.SetNumber)
							|| Is_Dry_Cliff_Or_Shore_At(land, book, x - 1, y + 2, fam.SetNumber));
					if (use_w23) {
						if (stamp_piece(Find_Cliff_Slot(book, fam.SetNumber, 22), x, y)) continue;
					}
					int const var = RMGCliffTile::Pick_Cliff01(cliff01_pick, true, rng);
					if (stamp_piece(Resolve_Family_Piece(book, fam, var - 1, rng), x, y)) continue;
				}
			}

			// Check 3x2 diagonal CLIFF19/20/21 (or WCliff28 joiner):
			// (x, y) rim, (x, y+1) HIGH, (x+1, y) free foot, (x+1, y+1) rim, (x+2, y+1) free foot.
			bool const diag21_shape = box.In(x + 2, y + 1)
				&& high[static_cast<std::size_t>(box.Idx(x, y + 1))] != 0
				&& is_target_free(x + 1, y + 1)
				&& is_foot_free(x + 1, y)
				&& is_foot_free(x + 2, y + 1);
			if (diag21_shape) {
				std::uint8_t const m2 = Compute_High_Mask(box, high, x + 1, y + 1);
				bool const m1_ok = ((m & DIR_S) != 0 && (m & (DIR_N | DIR_E)) == 0);
				bool const m2_ok = ((m2 & DIR_W) != 0 && (m2 & (DIR_N | DIR_E)) == 0);
				if (m1_ok && m2_ok) {
					bool use_w28 = fam.IsWaterCliff && is_foot_free(x + 2, y)
						&& (Is_Dry_Cliff_Or_Shore_At(land, book, x + 1, y - 1, fam.SetNumber)
							|| Is_Dry_Cliff_Or_Shore_At(land, book, x + 2, y - 1, fam.SetNumber));
					if (use_w28) {
						if (stamp_piece(Find_Cliff_Slot(book, fam.SetNumber, 27), x, y)) continue;
					}
					int const var = RMGCliffTile::Pick_Cliff21(cliff21_pick, true, rng);
					if (stamp_piece(Resolve_Family_Piece(book, fam, var - 1, rng), x, y)) continue;
				}
			}

			// Check 2x2 back outer corner CLIFF27 / CLIFF31 when (x,y)=SE, (x+1,y)=S, (x,y+1)=E and (x+1,y+1) HIGH.
			if ((m & (DIR_N | DIR_E | DIR_S | DIR_W)) == 0 && (m & DIR_SE) != 0
				&& box.In(x + 1, y + 1) && high[static_cast<std::size_t>(box.Idx(x + 1, y + 1))] != 0
				&& is_target_free(x + 1, y) && is_target_free(x, y + 1)) {
				std::uint8_t const me = Compute_High_Mask(box, high, x + 1, y);
				std::uint8_t const ms = Compute_High_Mask(box, high, x, y + 1);
				if ((me & (DIR_N | DIR_E | DIR_S | DIR_W)) == DIR_S && (ms & (DIR_N | DIR_E | DIR_S | DIR_W)) == DIR_E) {
					int const slot27 = (rng(0, 1) == 0) ? 26 : 30;
					if (stamp_piece(Resolve_Family_Piece(book, fam, slot27, rng), x, y)) continue;
				}
			}
		}
	}

	// Pass 2: Standard scan across target cells (matching MapClass::Place_Cliff + RMGHalfCliff::Make_Plan).
	for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
		for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
			if (!is_target_free(x, y)) continue;
			std::uint8_t const m = Compute_High_Mask(box, high, x, y);
			if (m == 0) continue;

			bool const south_low = is_low_open_at(x, y + 1);
			bool const east_low = is_low_open_at(x + 1, y);
			int canon_slot = -1;

			// 1. Inside corners (two adjacent cardinal high neighbors).
			if ((m & (DIR_N | DIR_W)) == (DIR_N | DIR_W)) {
				std::uint8_t const ms = Compute_High_Mask(box, high, x, y + 1);
				std::uint8_t const me = Compute_High_Mask(box, high, x + 1, y);
				bool const inner_rim = ((ms & DIR_W) != 0 || (me & DIR_N) != 0 || !is_foot_free(x + 1, y) || !is_foot_free(x, y + 1));
				if (inner_rim) {
					if (south_low && !east_low && is_foot_free(x, y + 1)) {
						canon_slot = 7;		// CLIFF08
					} else if (east_low && !south_low && is_foot_free(x + 1, y)) {
						canon_slot = 17;	// CLIFF18
					} else {
						canon_slot = 33;	// CLIFF34
					}
				} else {
					canon_slot = in_nw_pick.Pick_Variant(RMGCliffTile::IN_NW_POOL, 3, rng) - 1;
				}
			} else if ((m & (DIR_N | DIR_E)) == (DIR_N | DIR_E)) {
				if (south_low && is_foot_free(x, y + 1)) {
					canon_slot = 7;			// CLIFF08 (front south face needed)
				} else {
					canon_slot = 38;		// CLIFF39
				}
			} else if ((m & (DIR_E | DIR_S)) == (DIR_E | DIR_S)) {
				canon_slot = 32;			// CLIFF33
			} else if ((m & (DIR_S | DIR_W)) == (DIR_S | DIR_W)) {
				if (east_low && is_foot_free(x + 1, y)) {
					canon_slot = 17;		// CLIFF18 (front east face needed)
				} else {
					canon_slot = 39;		// CLIFF40
				}
			}
			// 2. Straight cardinal faces (with HistoryPicker anti-repetition and 2/1 span cadence).
			else if ((m & DIR_N) != 0) {
				// Count remaining straight N-high run length.
				int run = 1;
				while (x + run < box.X0 + box.W - 1 && is_target_free(x + run, y)) {
					std::uint8_t const mr = Compute_High_Mask(box, high, x + run, y);
					if ((mr & (DIR_N | DIR_E | DIR_S | DIR_W)) != DIR_N) break;
					if (!is_foot_free(x + run, y + 1)) break;
					++run;
				}
				bool const can_two = run >= 2 && is_foot_free(x, y + 1) && is_foot_free(x + 1, y + 1);
				if (can_two) {
					bool const mix = (run >= 3);
					int const var = RMGCliffTile::Pick_Straight(straight_pick[0], RMGCliffTile::NORTH_TWO_POOL, RMGCliffTile::NORTH_ONE, mix, rng);
					canon_slot = var - 1;
				} else if (is_foot_free(x, y + 1)) {
					canon_slot = RMGCliffTile::NORTH_ONE - 1;
					straight_pick[0].LastSpan = 1;
					straight_pick[0].TwosInRun = 0;
				} else {
					canon_slot = 33;		// Fallback inner rim if foot cell is occupied by another rim.
				}
			} else if ((m & DIR_W) != 0) {
				int run = 1;
				while (y + run < box.Y0 + box.H - 1 && is_target_free(x, y + run)) {
					std::uint8_t const mr = Compute_High_Mask(box, high, x, y + run);
					if ((mr & (DIR_N | DIR_E | DIR_S | DIR_W)) != DIR_W) break;
					if (!is_foot_free(x + 1, y + run)) break;
					++run;
				}
				bool const can_two = run >= 2 && is_foot_free(x + 1, y) && is_foot_free(x + 1, y + 1);
				if (can_two) {
					bool const mix = (run >= 3);
					int const var = RMGCliffTile::Pick_Straight(straight_pick[3], RMGCliffTile::WEST_TWO_POOL, RMGCliffTile::WEST_ONE, mix, rng);
					canon_slot = var - 1;
				} else if (is_foot_free(x + 1, y)) {
					canon_slot = RMGCliffTile::WEST_ONE - 1;
					straight_pick[3].LastSpan = 1;
					straight_pick[3].TwosInRun = 0;
				} else {
					canon_slot = 33;
				}
			} else if ((m & DIR_S) != 0) {
				int run = 1;
				while (x + run < box.X0 + box.W - 1 && is_target_free(x + run, y)) {
					std::uint8_t const mr = Compute_High_Mask(box, high, x + run, y);
					if ((mr & (DIR_N | DIR_E | DIR_S | DIR_W)) != DIR_S) break;
					++run;
				}
				if (run >= 2) {
					bool const mix = (run >= 3);
					int const var = RMGCliffTile::Pick_Straight(straight_pick[2], RMGCliffTile::SOUTH_TWO_POOL, RMGCliffTile::SOUTH_ONE, mix, rng);
					canon_slot = var - 1;
				} else {
					canon_slot = RMGCliffTile::SOUTH_ONE - 1;
					straight_pick[2].LastSpan = 1;
					straight_pick[2].TwosInRun = 0;
				}
			} else if ((m & DIR_E) != 0) {
				int run = 1;
				while (y + run < box.Y0 + box.H - 1 && is_target_free(x, y + run)) {
					std::uint8_t const mr = Compute_High_Mask(box, high, x, y + run);
					if ((mr & (DIR_N | DIR_E | DIR_S | DIR_W)) != DIR_E) break;
					++run;
				}
				if (run >= 2) {
					bool const mix = (run >= 3);
					int const var = RMGCliffTile::Pick_Straight(straight_pick[1], RMGCliffTile::EAST_TWO_POOL, RMGCliffTile::EAST_ONE, mix, rng);
					canon_slot = var - 1;
				} else {
					canon_slot = RMGCliffTile::EAST_ONE - 1;
					straight_pick[1].LastSpan = 1;
					straight_pick[1].TwosInRun = 0;
				}
			}
			// 3. Outside corners (lone diagonal high neighbor).
			else if ((m & DIR_NE) != 0) {
				canon_slot = is_foot_free(x, y + 1) ? 1 : 38;		// CLIFF02 (1x2)
			} else if ((m & DIR_SW) != 0) {
				canon_slot = is_foot_free(x + 1, y) ? 21 : 39;		// CLIFF22 (2x1)
			} else if ((m & DIR_SE) != 0) {
				canon_slot = out_se_pick.Pick_Variant(RMGCliffTile::OUT_SE_POOL, 2, rng) - 1;
			} else if ((m & DIR_NW) != 0) {
				canon_slot = out_nw_pick.Pick_Variant(RMGCliffTile::OUT_NW_POOL, 3, rng) - 1;
			}

			if (canon_slot < 0) continue;
			CliffPiece const * cp = Resolve_Family_Piece(book, fam, canon_slot, rng);
			if (!stamp_piece(cp, x, y)) {
				// Fallback to 1-cell single piece if a 2-cell piece collided with a tight corner.
				int fallback_slot = -1;
				if (canon_slot >= 4 && canon_slot <= 6) fallback_slot = 7;
				else if (canon_slot >= 14 && canon_slot <= 16) fallback_slot = 17;
				else if (canon_slot >= 22 && canon_slot <= 24) fallback_slot = 25;
				else if (canon_slot >= 34 && canon_slot <= 36) fallback_slot = 37;
				if (fallback_slot >= 0) {
					stamp_piece(Resolve_Family_Piece(book, fam, fallback_slot, rng), x, y);
				}
			}
		}
	}

	// Pass 3 (closed ring / concave pocket safety): ensure every low pocket cell between an N-rim and a W-rim is walled.
	for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
		for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
			int const idx = box.Idx(x, y);
			if (placed[static_cast<std::size_t>(idx)].Written || high[static_cast<std::size_t>(idx)] != 0
				|| standing_cliff[static_cast<std::size_t>(idx)] != 0) {
				continue;
			}
			bool const rim_n = placed[static_cast<std::size_t>(box.Idx(x, y - 1))].IsRim;
			bool const rim_w = placed[static_cast<std::size_t>(box.Idx(x - 1, y))].IsRim;
			if (rim_n && rim_w && high[static_cast<std::size_t>(box.Idx(x - 1, y - 1))] != 0) {
				int const var = out_nw_pick.Pick_Variant(RMGCliffTile::OUT_NW_POOL, 3, rng);
				stamp_piece(Resolve_Family_Piece(book, fam, var - 1, rng), x, y);
			}
		}
	}

	// ---- Collect all edited cells (cliffs + closed-ring interior lift/lower) ----
	int const clear_tile = Clear_Tile_Id(base);
	int const water_tile_base = Water_1x1_Tile(base, opts.Variant);
	std::vector<MapLand::CellEdit> edits;
	std::vector<Place> shown;
	std::unordered_map<std::uint64_t, MapLand::Cell> after_map;

	auto add_edit = [&](int x, int y, MapLand::Cell const & after) {
		MapLand::Cell const * const before = land.Get(x, y);
		if (before == nullptr) return;
		shown.push_back(Place{x, y});
		after_map[Pack_Place(x, y)] = after;
		if (!(after == *before)) {
			edits.push_back(MapLand::CellEdit{x, y, *before, after});
		}
	};

	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			int const idx = box.Idx(x, y);
			PlacedCell const & pc = placed[static_cast<std::size_t>(idx)];
			if (pc.Written) {
				MapLand::Cell const * const before = land.Get(x, y);
				if (before == nullptr) continue;
				MapLand::Cell after = *before;
				after.Present = true;
				after.Tile = pc.Tile;
				after.SubTile = pc.SubTile;
				after.Height = static_cast<std::int8_t>(std::clamp(pc.Height, 0, MAX_HEIGHT));
				// Cliff subtiles are Ground::ROCK -> clear Tiberium overlay per landbrush.h.
				if (Is_Tiberium_Overlay(after.Overlay)) {
					after.Overlay = MapLand::OVERLAY_NONE;
					after.OverlayData = 0;
				}
				add_edit(x, y, after);
			} else if (closed && opts.FillInside) {
				bool const is_fill = !is_pit ? (high[static_cast<std::size_t>(idx)] != 0)
					: (interior_mask[static_cast<std::size_t>(idx)] != 0 && high[static_cast<std::size_t>(idx)] == 0);
				if (!is_fill) continue;
				MapLand::Cell const * const before = land.Get(x, y);
				if (before == nullptr) continue;
				MapLand::Cell after = *before;
				after.Present = true;
				if (!is_pit) {
					int const nh = std::clamp(static_cast<int>(before->Height) + drop, high_h, MAX_HEIGHT);
					after.Height = static_cast<std::int8_t>(nh);
					if (fam.IsWaterCliff && Is_Water_Tile(base, before->Tile)) {
						after.Tile = clear_tile;
						after.SubTile = 0;
					}
				} else {
					int const nh = std::clamp(static_cast<int>(before->Height) - drop, 0, base_h);
					after.Height = static_cast<std::int8_t>(nh);
					if (fam.IsWaterCliff && water_tile_base >= 0) {
						after.Tile = Water_1x1_Tile(base, opts.Variant + x + y);
						after.SubTile = 0;
						if (Is_Tiberium_Overlay(after.Overlay)) {
							after.Overlay = MapLand::OVERLAY_NONE;
							after.OverlayData = 0;
						}
					}
				}
				add_edit(x, y, after);
			}
		}
	}

	if (shown.empty()) {
		return Refuse("Could not fit a cliff along this line.", contour);
	}

	// ---- Standing rule & protection verification ----
	StandingIndex const sidx(standing);

	auto read_after = [&](int x, int y) -> MapLand::Cell const * {
		auto const it = after_map.find(Pack_Place(x, y));
		if (it != after_map.end()) return &it->second;
		return land.Get(x, y);
	};

	// 1. Verify no edited cell hits protected map features (bridges, tunnels, roads, walls, rail overlays, standing cliffs/shores/ramps).
	for (MapLand::CellEdit const & ed : edits) {
		Place const p{ed.X, ed.Y};
		if (Has_Tube_At(land, p)) return Refuse("A tunnel is in the way.", shown);
		if (char const * const ov = Overlay_Block_Reason(ed.Before.Overlay)) {
			return Refuse(ov, shown);
		}
		if (char const * const tr = Protected_Tile_Reason(base, book, ed.Before.Tile, ed.Before.SubTile)) {
			return Refuse(tr, shown);
		}
		// Never overwrite part of an unrelated multi-cell tile (e.g. a 2x2 water tile or decorative multi-cell ground tile) partially!
		if (ed.Before.Tile != MapLand::TILE_NONE && ed.Before.Tile >= 0) {
			TileShape const & bsh = base.Shape(ed.Before.Tile);
			if (bsh.Exists() && (bsh.Width > 1 || bsh.Height > 1)) {
				int const bsx = ed.Before.SubTile % bsh.Width;
				int const bsy = ed.Before.SubTile / bsh.Width;
				int const box_ox = ed.X - bsx;
				int const box_oy = ed.Y - bsy;
				for (int py = 0; py < bsh.Height; ++py) {
					for (int px = 0; px < bsh.Width; ++px) {
						int const sub = py * bsh.Width + px;
						if (!bsh.Subs[static_cast<std::size_t>(sub)].Present) continue;
						int const nx = box_ox + px;
						int const ny = box_oy + py;
						MapLand::Cell const * const nc = land.Get(nx, ny);
						if (nc != nullptr && nc->Tile == ed.Before.Tile && nc->SubTile == sub) {
							if (after_map.find(Pack_Place(nx, ny)) == after_map.end()) {
								// Allow splitting multi-cell 2x2 WaterSet into 1x1 WaterSet by converting remaining subtiles cleanly!
								if (Is_Water_Tile(base, ed.Before.Tile) && water_tile_base >= 0) {
									MapLand::Cell rep = *nc;
									rep.Tile = Water_1x1_Tile(base, opts.Variant + nx + ny);
									rep.SubTile = 0;
									after_map[Pack_Place(nx, ny)] = rep;
								} else {
									return Refuse("Another tile is in the way.", shown);
								}
							}
						}
					}
				}
			}
		}
	}

	// Flush any 2x2 WaterSet cells that were converted to 1x1 WaterSet to avoid half-tiles.
	for (auto const & kv : after_map) {
		int const x = static_cast<int>(kv.first >> 32);
		int const y = static_cast<int>(kv.first & 0xFFFFFFFFu);
		bool already = false;
		for (MapLand::CellEdit const & ed : edits) {
			if (ed.X == x && ed.Y == y) { already = true; break; }
		}
		if (!already) {
			MapLand::Cell const * const before = land.Get(x, y);
			if (before != nullptr && !(kv.second == *before)) {
				edits.push_back(MapLand::CellEdit{x, y, *before, kv.second});
			}
		}
	}

	// 2. Verify standing objects (Buildings, Trees, Units) on edited cells AND behind-cliff halo.
	auto is_cell_passable_after = [&](int x, int y) -> bool {
		if (!land.In_Bounds(x, y)) return false;
		MapLand::Cell const * const c = read_after(x, y);
		if (c == nullptr || !c->Present) return false;
		if (Is_Wall_Overlay(c->Overlay)) return false;
		SubShape const sub = Read_Sub(base, *c);
		if (sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK || sub.Kind == Ground::TUNNEL) return false;
		if (book.Cliff_Of(c->Tile) != nullptr) return false;

		// Full cliff back impassability (cell.cpp:1476-1482).
		for (int i = 0; i < 6; ++i) {
			MapLand::Cell const * const nb = read_after(x + FULL_BACK_DX[i], y + FULL_BACK_DY[i]);
			if (nb != nullptr && nb->Present && nb->Height >= c->Height + 4) {
				return false;
			}
		}
		// Half cliff back impassability (halfcliff.h:692-700).
		if (sub.Ramp == 0) {
			HalfCliff::BackNeighbour nb[HalfCliff::BACK_NEIGHBOURS];
			for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
				MapLand::Cell const * const nc = read_after(x + HalfCliff::BACK_DX[i], y + HalfCliff::BACK_DY[i]);
				nb[i].Height = (nc != nullptr && nc->Present) ? nc->Height : 0;
				nb[i].HalfRock = (nc != nullptr && nc->Present && nc->Height >= c->Height + HalfCliff::LEVELS
					&& Is_Half_Rock_Cell(base, book, *nc));
			}
			if (HalfCliff::Back_Row_Closed(c->Height, false, nb)) return false;
		}
		return true;
	};

	if (!sidx.Map.empty()) {
		for (MapLand::CellEdit const & ed : edits) {
			StandKind const sk = sidx.At(ed.X, ed.Y);
			if (sk == StandKind::NONE) continue;
			if (sk == StandKind::BUILDING || sk == StandKind::TREE || sk == StandKind::OTHER) {
				// Any cliff tile, height change, or impassable ground refuses buildings/trees.
				return Refuse(Stand_Reason(sk), shown);
			}
			if (sk == StandKind::UNIT) {
				// Units ride flat plateau height changes, refused if cell becomes impassable.
				if (!is_cell_passable_after(ed.X, ed.Y)) {
					return Refuse("A unit is in the way.", shown);
				}
			}
		}
		// Check 2-cell halo around edited cells for standing objects trapped behind a new cliff!
		for (int y = std::max(1, box.Y0 - 2); y <= std::min(land.Extent() - 1, box.Y0 + box.H + 1); ++y) {
			for (int x = std::max(1, box.X0 - 2); x <= std::min(land.Extent() - 1, box.X0 + box.W + 1); ++x) {
				StandKind const sk = sidx.At(x, y);
				if (sk == StandKind::NONE) continue;
				if (after_map.find(Pack_Place(x, y)) != after_map.end()) continue;
				if (!is_cell_passable_after(x, y)) {
					// Check if it was passable BEFORE our edit (don't blame unrelated pre-existing terrain).
					MapLand::Cell const * const bc = land.Get(x, y);
					if (bc == nullptr || !bc->Present) continue;
					SubShape const bsub = Read_Sub(base, *bc);
					if (bsub.Kind == Ground::WATER || bsub.Kind == Ground::ROCK || bsub.Kind == Ground::TUNNEL) continue;
					bool was_back_closed = false;
					for (int i = 0; i < 6; ++i) {
						MapLand::Cell const * const nb = land.Get(x + FULL_BACK_DX[i], y + FULL_BACK_DY[i]);
						if (nb != nullptr && nb->Present && nb->Height >= bc->Height + 4) was_back_closed = true;
					}
					if (!was_back_closed && bsub.Ramp == 0) {
						HalfCliff::BackNeighbour nb[HalfCliff::BACK_NEIGHBOURS];
						for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
							MapLand::Cell const * const nc = land.Get(x + HalfCliff::BACK_DX[i], y + HalfCliff::BACK_DY[i]);
							nb[i].Height = (nc != nullptr && nc->Present) ? nc->Height : 0;
							nb[i].HalfRock = (nc != nullptr && nc->Present && nc->Height >= bc->Height + HalfCliff::LEVELS
								&& Is_Half_Rock_Cell(base, book, *nc));
						}
						was_back_closed = HalfCliff::Back_Row_Closed(bc->Height, false, nb);
					}
					if (!was_back_closed) {
						return Refuse(Stand_Reason(sk), shown);
					}
				}
			}
		}
	}

	// 3. Soundness check along the planned contour: zero unwalled cliff steps and zero missing front feet!
	for (MapLand::CellEdit const & ed : edits) {
		MapLand::Cell const * const cur = read_after(ed.X, ed.Y);
		if (cur == nullptr || !cur->Present) continue;
		SubShape const csub = Read_Sub(base, *cur);
		bool const c_is_cliff = (book.Cliff_Of(cur->Tile) != nullptr || csub.Kind == Ground::ROCK);

		// On a closed ring (or when re-walling an existing step), two adjacent passable non-ramp cells must not jump >= 2.
		if (!c_is_cliff && csub.Ramp == 0) {
			for (int d = 0; d < 4; ++d) {
				int const nx = ed.X + SIDE_DX[d];
				int const ny = ed.Y + SIDE_DY[d];
				if (!land.In_Bounds(nx, ny)) continue;
				MapLand::Cell const * const nb = read_after(nx, ny);
				if (nb == nullptr || !nb->Present) continue;
				SubShape const nsub = Read_Sub(base, *nb);
				bool const n_is_cliff = (book.Cliff_Of(nb->Tile) != nullptr || nsub.Kind == Ground::ROCK);
				if (!n_is_cliff && nsub.Ramp == 0 && std::abs(static_cast<int>(cur->Height) - static_cast<int>(nb->Height)) >= 2) {
					return Refuse("This cliff would leave an unwalled drop.", shown);
				}
			}
		}
	}

	// Ensure every newly placed cliff piece has ALL present subtiles written (zero torn half-tiles).
	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			PlacedCell const & pc = placed[static_cast<std::size_t>(box.Idx(x, y))];
			if (!pc.Written) continue;
			CliffPiece const * const cp = book.Cliff_Of(pc.Tile);
			if (cp == nullptr) continue;
			int const ox = x - (pc.SubTile % cp->Width);
			int const oy = y - (pc.SubTile / cp->Width);
			for (int py = 0; py < cp->Height; ++py) {
				for (int px = 0; px < cp->Width; ++px) {
					int const sub = py * cp->Width + px;
					if (((cp->PresentMask >> sub) & 1u) == 0) continue;
					MapLand::Cell const * const sc = read_after(ox + px, oy + py);
					if (sc == nullptr || sc->Tile != pc.Tile || sc->SubTile != sub) {
						return Refuse("Not enough room for a whole cliff piece here.", shown);
					}
				}
			}
		}
	}

	Plan plan;
	plan.Cells.Edits = std::move(edits);
	plan.Shown = Unique_Places(std::move(shown));
	return plan;
}

}
