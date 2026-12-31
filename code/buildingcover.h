/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
 * Presentation-only depth and front-cover math for fires, flames, and explosions
 * occurring on or against 3D buildings and 2D z-shaped buildings
 * (building3d.h, building.cpp, shaderfx.cpp, anim.cpp).
 *
 * Depth key convention (cfxdepth.h, fs_gpumesh.sc, fs_gpusprite.sc):
 *   smaller key = nearer viewer.
 *   effect corner at tactical row r with depth offset z has key = 32768 - r + z.
 *   3D building pixel has own_key = 32768 + ZAdjust - DrawY - Key_Front(x, y, z).
 *   2D z-shaped building pixel has key = body_key - ZShape_Byte(zx, zy).
 *
 * No engine or bgfx types; unit-tested standalone.
 */
namespace BuildingCover {

inline constexpr int COVER_BANDS = 16;
inline constexpr float BAND_MIN_X = -160.0f;
inline constexpr float BAND_MAX_X = 160.0f;
inline constexpr float BAND_STEP_X = (BAND_MAX_X - BAND_MIN_X) / float(COVER_BANDS);
inline constexpr float BAND_EMPTY = -1.0e9f;

inline constexpr float INV_SQRT2 = 0.70710678118654752440f;
inline constexpr float FRONT_GPY = 0.35355339059327376220f;	// 0.5 * INV_SQRT2
inline constexpr float FRONT_Z   = 0.28867513459481288225f;	// 1.15470054 - 0.86602540

inline constexpr int CELL_LEPTONS = 256;
inline constexpr int DEFAULT_EDGE_LEPTONS = 48;
inline constexpr int DEFAULT_MAX_ABOVE = 512;
inline constexpr int DEFAULT_MAX_BELOW = 128;

// Horizontal column profile of a 3D building's nearest depth front (Key_Front), binned by screen-X offset from DrawX.
struct BandProfile
{
	float OverallFront = 0.0f;
	float Bands[COVER_BANDS];
	bool Valid = false;

	BandProfile()
	{
		Reset();
	}

	void Reset(void)
	{
		OverallFront = 0.0f;
		for (int i = 0; i < COVER_BANDS; ++i) {
			Bands[i] = BAND_EMPTY;
		}
		Valid = false;
	}

	void Add_Vertex(float wx, float wy, float wz)
	{
		float const local_x = INV_SQRT2 * (wx + wy);
		float const front = FRONT_GPY * (wx - wy) + FRONT_Z * wz;
		if (!Valid) {
			OverallFront = front;
			Valid = true;
		} else if (front > OverallFront) {
			OverallFront = front;
		}
		int const bin = std::clamp(int(std::floor((local_x - BAND_MIN_X) / BAND_STEP_X)), 0, COVER_BANDS - 1);
		if (front > Bands[bin]) {
			Bands[bin] = front;
		}
	}

	// Nearest front among columns overlapping [local_x - reach_x, local_x + reach_x]; falls back to OverallFront if empty.
	float Query_Front(float local_x, float reach_x) const
	{
		if (!Valid) {
			return 0.0f;
		}
		if (reach_x <= 0.0f) {
			return OverallFront;
		}
		int const b0 = std::clamp(int(std::floor((local_x - reach_x - BAND_MIN_X) / BAND_STEP_X)), 0, COVER_BANDS - 1);
		int const b1 = std::clamp(int(std::floor((local_x + reach_x - BAND_MIN_X) / BAND_STEP_X)), 0, COVER_BANDS - 1);
		float best = BAND_EMPTY;
		for (int b = b0; b <= b1; ++b) {
			if (Bands[b] > best) {
				best = Bands[b];
			}
		}
		return (best > BAND_EMPTY * 0.5f) ? best : OverallFront;
	}
};

// True if world coordinate (px, py, pz) lies inside (or within edge_leptons of) a building's cell footprint and vertical span.
inline bool In_Footprint(int px, int py, int pz, int cell_x, int cell_y, int w_cells, int h_cells, int base_z,
	int edge_leptons = DEFAULT_EDGE_LEPTONS, int max_above = DEFAULT_MAX_ABOVE, int max_below = DEFAULT_MAX_BELOW)
{
	if (w_cells <= 0 || h_cells <= 0) {
		return false;
	}
	int const x0 = cell_x * CELL_LEPTONS - edge_leptons;
	int const y0 = cell_y * CELL_LEPTONS - edge_leptons;
	int const x1 = (cell_x + w_cells) * CELL_LEPTONS + edge_leptons;
	int const y1 = (cell_y + h_cells) * CELL_LEPTONS + edge_leptons;
	if (px < x0 || px > x1 || py < y0 || py > y1) {
		return false;
	}
	int const dz = pz - base_z;
	return dz >= -max_below && dz <= max_above;
}

// Minimum non-negative depth pull needed so an effect at (at_y, at_z_px) clears a surface whose nearest depth key is surface_min_key.
inline int Cover_For_Key(float surface_min_key, float at_y, int at_z_px, int margin = 2)
{
	float const at_key = 32768.0f - at_y - float(at_z_px);
	float const need = at_key - surface_min_key + float(margin);
	return (need > 0.0f) ? int(std::ceil(need)) : 0;
}

// Exact cover for a 3D building mesh drawn at (draw_y, bldg_z_adjust) with front extent mesh_front.
inline int Cover_For_3D(float draw_y, int bldg_z_adjust, float mesh_front, float at_y, int at_z_px, int margin = 2)
{
	float const bldg_min_key = 32768.0f + float(bldg_z_adjust) - draw_y - mesh_front;
	return Cover_For_Key(bldg_min_key, at_y, at_z_px, margin);
}

// Maximum signed z-shape byte in [x0, x1) x [y0, y1) (BUILDNGZ.SHP: z = body_key - signed_byte, so max byte gives nearest key).
inline int ZShape_Max_Byte(unsigned char const * data, int width, int height, int x0, int y0, int x1, int y1)
{
	if (data == nullptr || width <= 0 || height <= 0) {
		return 0;
	}
	int const cx0 = std::clamp(x0, 0, width);
	int const cy0 = std::clamp(y0, 0, height);
	int const cx1 = std::clamp(x1, 0, width);
	int const cy1 = std::clamp(y1, 0, height);
	if (cx0 >= cx1 || cy0 >= cy1) {
		return 0;
	}
	int best = -128;
	bool any = false;
	for (int y = cy0; y < cy1; ++y) {
		unsigned char const * row = data + size_t(y) * size_t(width);
		for (int x = cx0; x < cx1; ++x) {
			int const raw = int(row[x]);
			int const signed_val = (raw > 127) ? (raw - 256) : raw;
			if (!any || signed_val > best) {
				best = signed_val;
				any = true;
			}
		}
	}
	return any ? best : 0;
}

// Combines an animation's ZAdjust with vehicle and building cover without double-stacking building cover on top of ZAdjust.
// Identical to (base_zadjust - veh_cover) when bldg_cover <= 0.
inline int Effective_ZAdjust(int base_zadjust, int veh_cover, int bldg_cover)
{
	int const base = base_zadjust - std::max(0, veh_cover);
	if (bldg_cover <= 0) {
		return base;
	}
	return std::min(base, -bldg_cover);
}

// Combines a shader effect's built-in depth bias with cover without over-stacking beyond what clears the structure.
inline float Effective_Bias(float base_bias, int cover, float extra = 4.0f)
{
	if (cover <= 0) {
		return base_bias;
	}
	return std::max(base_bias, float(cover) + extra);
}

// Depth offset for a quad shifted vertically from origin_y to quad_y while keeping the origin's depth key.
inline float Shifted_Depth(float z_origin, float origin_y, float quad_y)
{
	return z_origin + (quad_y - origin_y);
}

// Top and bottom depth offsets for an explosion/smoke/glow box centered at cy with half-height ry anchored at origin_y:
//   - Bottom edge holds origin's depth key K0 = 32768 - origin_y + z_origin (never sinks behind the building front, never pokes south).
//   - Top edge rises at -1/3 depth key per row above origin_y (matching ZGRAD_90DEG upright sprites).
inline void Blast_Box_Depths(float origin_y, float cy, float ry, float z_origin, float & out_z_top, float & out_z_bottom)
{
	float const top_y = cy - ry;
	float const bot_y = cy + ry;
	float const rise = std::max(0.0f, origin_y - top_y);
	out_z_top = z_origin + (top_y - origin_y) - rise * (1.0f / 3.0f);
	out_z_bottom = z_origin + (bot_y - origin_y);
}

// The row at which flat ground of depth offset z_flat comes as near as a box holding the key of origin_y: from there down
// a box that keeps its key is hidden by the ground in one straight line, so it has to follow the ground instead.
inline float Flat_Row(float origin_y, float z_origin, float z_flat)
{
	return origin_y + std::max(0.0f, z_flat - z_origin);
}

// Keeps a stream segment (y0, z0) -> (y1, z1) continuous in front of a building when entering or exiting its footprint,
// without pulling a nearer foreground endpoint south of units standing in front of it.
inline void Line_Segment_Depths(float y0, float y1, int c0, int c1, float & z0, float & z1)
{
	if (c1 > 0 && y0 >= y1) {
		z0 = std::min(z0, z1 + (y0 - y1));
	}
	if (c0 > 0 && y1 >= y0) {
		z1 = std::min(z1, z0 + (y1 - y0));
	}
}

} // namespace BuildingCover
