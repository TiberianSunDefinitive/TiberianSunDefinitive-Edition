/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The fine water depth of the GPU world view (docs/gpu_water_stealth.md section 3.19): SUB x SUB texels a cell, each the
// distance in cells from its centre to the nearest bank plus that bank's head start, clamped to RANGE. A beach (the dry art
// of a shore piece) starts at 0, a rock in a water tile at ROCK, anything steep (cliffs, falls, ice, bridge heads, the map's
// edge, water at another height) at STEEP, so the water beside it is deep at once. A bank texel holds its own head start.
// Pure and deterministic; it reads a copy of the map's tiles and is used only to draw.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace WaterDepthField {

constexpr int SUB = 4;					// Texels a cell, each way.
constexpr float RANGE = 4.0f;			// Cells stored as 255.
constexpr float STEEP = 1.5f;
constexpr float ROCK = 0.35f;
constexpr float BEACH = 0.0f;
// A texel's value depends only on banks within RANGE cells, so a rebuild of some rows reads this many cells round them.
constexpr int REACH_CELLS = 5;
constexpr uint8_t DEEP = 255;

// One cell of the input: which of its SUB x SUB sub-samples are water (bit sy * SUB + sx), the head start of the others, and
// the height of its water.
struct CellIn
{
	uint16_t Water = 0;
	float Head = STEEP;
	int8_t Height = 0;
};


inline uint8_t Quantise(float cells)
{
	return uint8_t(std::lround(std::clamp(cells, 0.0f, RANGE) * (255.0f / RANGE)));
}


inline float Cells_Of(uint8_t value)
{
	return float(value) * (RANGE / 255.0f);
}


/// <summary>
/// Writes the texels of cells cx0..cx1 by cy0..cy1 into out (row stride out_stride texels, texel (x, y) of the map at
/// out[x + y * out_stride]) from cells, an n by n grid indexed x + y * n, and water_out (if not null, the same layout) with 1
/// on water texels and 0 on banks. Texels outside those cells are left as they are.
/// </summary>
inline void Build(CellIn const * cells, int n, int cx0, int cy0, int cx1, int cy1, uint8_t * out, size_t out_stride, uint8_t * water_out = nullptr)
{
	cx0 = std::max(cx0, 0);
	cy0 = std::max(cy0, 0);
	cx1 = std::min(cx1, n - 1);
	cy1 = std::min(cy1, n - 1);
	if (cx1 < cx0 || cy1 < cy0) {
		return;
	}
	int const wx0 = std::max(cx0 - REACH_CELLS, 0);
	int const wy0 = std::max(cy0 - REACH_CELLS, 0);
	int const wx1 = std::min(cx1 + REACH_CELLS, n - 1);
	int const wy1 = std::min(cy1 + REACH_CELLS, n - 1);
	int const fw = (wx1 - wx0 + 1) * SUB;
	int const fh = (wy1 - wy0 + 1) * SUB;
	float const far_away = 1.0e6f;
	std::vector<float> d(size_t(fw) * size_t(fh), 0.0f);
	std::vector<int16_t> lev(size_t(fw) * size_t(fh), -1000);		// The water's height on water texels, -1000 on banks.
	std::vector<int16_t> bank_lev(size_t(fw) * size_t(fh), -1000);	// Bank elevation on non-water texels, -1000 on water.
	for (int cy = wy0; cy <= wy1; ++cy) {
		for (int cx = wx0; cx <= wx1; ++cx) {
			CellIn const & c = cells[size_t(cx) + size_t(cy) * size_t(n)];
			for (int sy = 0; sy < SUB; ++sy) {
				for (int sx = 0; sx < SUB; ++sx) {
					size_t const f = size_t((cx - wx0) * SUB + sx) + size_t((cy - wy0) * SUB + sy) * size_t(fw);
					if ((c.Water >> (sy * SUB + sx)) & 1u) {
						d[f] = far_away;
						lev[f] = c.Height;
					} else {
						d[f] = c.Head;
						bank_lev[f] = c.Height;
					}
				}
			}
		}
	}
	// Two chamfer passes (steps of 1 / SUB cell, diagonals 1.414 times that), flowing only between water texels of one height.
	float const s1 = 1.0f / float(SUB);
	float const s2 = 1.41421356f / float(SUB);
	auto relax = [&](int x, int y, int nx, int ny, float step) {
		if (nx < 0 || ny < 0 || nx >= fw || ny >= fh) {
			return;
		}
		size_t const a = size_t(x) + size_t(y) * size_t(fw);
		size_t const b = size_t(nx) + size_t(ny) * size_t(fw);
		if (lev[a] == -1000) {
			return;
		}
		if (lev[b] != -1000 && lev[b] != lev[a]) {
			d[a] = std::min(d[a], STEEP + step);
			return;
		}
		if (lev[b] == -1000 && bank_lev[b] != -1000 && std::abs(int(bank_lev[b]) - int(lev[a])) >= 2) {
			d[a] = std::min(d[a], STEEP + step);
			return;
		}
		d[a] = std::min(d[a], d[b] + step);
	};
	for (int y = 0; y < fh; ++y) {
		for (int x = 0; x < fw; ++x) {
			relax(x, y, x - 1, y, s1);
			relax(x, y, x, y - 1, s1);
			relax(x, y, x - 1, y - 1, s2);
			relax(x, y, x + 1, y - 1, s2);
		}
	}
	for (int y = fh - 1; y >= 0; --y) {
		for (int x = fw - 1; x >= 0; --x) {
			relax(x, y, x + 1, y, s1);
			relax(x, y, x, y + 1, s1);
			relax(x, y, x + 1, y + 1, s2);
			relax(x, y, x - 1, y + 1, s2);
		}
	}
	for (int ty = cy0 * SUB; ty < (cy1 + 1) * SUB; ++ty) {
		for (int tx = cx0 * SUB; tx < (cx1 + 1) * SUB; ++tx) {
			size_t const f = size_t(tx - wx0 * SUB) + size_t(ty - wy0 * SUB) * size_t(fw);
			out[size_t(tx) + size_t(ty) * out_stride] = Quantise(d[f]);
			if (water_out != nullptr) {
				water_out[size_t(tx) + size_t(ty) * out_stride] = (lev[f] != -1000) ? 1 : 0;
			}
		}
	}
}


/// <summary>
/// Halo-banded parallel build over cell rows cy0..cy1. Each band calls Build with its own REACH_CELLS halo and writes
/// strictly disjoint output rows, producing bit-identical results to a single serial Build.
/// </summary>
template <typename RunBands>
inline void Build_Parallel(CellIn const * cells, int n, int cx0, int cy0, int cx1, int cy1, uint8_t * out, size_t out_stride, uint8_t * water_out, RunBands && run_bands)
{
	cx0 = std::max(cx0, 0);
	cy0 = std::max(cy0, 0);
	cx1 = std::min(cx1, n - 1);
	cy1 = std::min(cy1, n - 1);
	if (cx1 < cx0 || cy1 < cy0) {
		return;
	}
	int const rows = cy1 - cy0 + 1;
	run_bands(rows, 32, [&](int r_begin, int r_end) {
		if (r_end > r_begin) {
			Build(cells, n, cx0, cy0 + r_begin, cx1, cy0 + r_end - 1, out, out_stride, water_out);
		}
	});
}


/// <summary>
/// The field at a map position in cells (bilinear between texel centres, as the terrain shader reads it), in cells.
/// field is n * SUB texels square.
/// </summary>
inline float Sample(uint8_t const * field, int n, float cell_x, float cell_y)
{
	int const fn = n * SUB;
	float const fx = cell_x * float(SUB) - 0.5f;
	float const fy = cell_y * float(SUB) - 0.5f;
	int const x0 = int(std::floor(fx));
	int const y0 = int(std::floor(fy));
	float const ax = fx - float(x0);
	float const ay = fy - float(y0);
	auto at = [&](int x, int y) {
		x = std::clamp(x, 0, fn - 1);
		y = std::clamp(y, 0, fn - 1);
		return Cells_Of(field[size_t(x) + size_t(y) * size_t(fn)]);
	};
	float const top = at(x0, y0) + (at(x0 + 1, y0) - at(x0, y0)) * ax;
	float const bottom = at(x0, y0 + 1) + (at(x0 + 1, y0 + 1) - at(x0, y0 + 1)) * ax;
	return top + (bottom - top) * ay;
}

}	// namespace WaterDepthField
