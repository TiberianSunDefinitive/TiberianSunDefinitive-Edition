/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The surf of wide water on the ground of sheets (shaders/water_surf.sh): lines of foam that run in on the bank, break at
// steep ones and run up flat ones. The shader needs, two texels a cell, how far a place lies from the water's edge, how wide
// the water is and how steep its nearest bank. Pure and deterministic; it reads copies of the map's cells and is used only to draw.

#pragma once

#include "motionmap.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace WaterSurf {

constexpr int SUB = 2;					// Texels a cell, each way.
constexpr int MASK_SUB = 4;				// Texels a cell of the water mask (WaterDepthField::SUB).
constexpr float LAND = 1.5f;			// The distance is stored from this many cells inland
constexpr float SEA = 5.0f;				// to this many out on the water.
constexpr int WINDOW = 21;				// Mask texels searched each way: SEA and a little more.
constexpr int WIDE_SPREAD = 2;			// Cells round wide water that take its share, so the shore is as wide as its water.

struct Look
{
	// The lines. Lengths are cells, times seconds.
	static constexpr float PERIOD = MotionMap::Look::SURF_PERIOD;	// One clock for all of it, and for the foam in the pictures.
	static constexpr float SPACING = 1.45f;		// From one line to the next.
	static constexpr float START = 4.3f;		// A line begins to break this far out
	static constexpr float WHOLE = 1.0f;		// and is as white as it gets from here.
	static constexpr float FOAM = 0.78f;
	static constexpr float CREST = 0.065f;		// The width of the crest,
	static constexpr float TRAIL = 0.30f;		// of the threads it leaves behind,
	static constexpr float LACE = 0.40f;		// and how thick those are (at 1 without holes).
	static constexpr float WEB = 3.3f;			// Waves of the noise the threads follow, a cell.
	static constexpr float BROKEN = 0.25f;		// How much of a line is missing: -1 nothing, 1 nearly all.
	static constexpr float YOUNG = 0.25f;		// A line begins as threads this thin.
	static constexpr float FROTH = 0.40f;		// How white the thin places in the foam are.
	static constexpr float BEND = 0.20f;		// How far slow noise bends the lines.
	static constexpr float BETWEEN = 0.25f;		// Midway between two banks the distance to them hardly changes: below this slope no line runs,
	static constexpr float BESIDE = 0.60f;		// from this one on it is whole.
	static constexpr float SWELL = 0.10f;		// Light and shade of the wave under a line.
	static constexpr float EDGE = 0.10f;		// The painted water ends this far inland of the mask's edge,
	static constexpr float EDGE_STEEP = 0.40f;	// at the foot of a cliff this far.

	// Up the beach and back.
	static constexpr float SAND = 0.55f;		// How far a wave runs up sand,
	static constexpr float COBBLES = 0.28f;		// cobbles
	static constexpr float BANK = 0.10f;		// and any other ground.
	static constexpr float UNEVEN = 0.45f;		// The share of it that differs from wave to wave and along the shore.
	static constexpr float RISE = 1.6f;
	static constexpr float FALL = 3.4f;
	static constexpr float DRY = 7.0f;			// Until the sand it has left is dry.
	static constexpr float DARK = 0.34f;		// Wet sand: how much darker,
	static constexpr float RICH = 0.16f;		// how much richer in colour,
	static constexpr float SHINE = 0.17f;		// how much of the sky lies on it.
	static constexpr float FILM = 0.30f;		// The sheet of water over it: how much of the sky,
	static constexpr float FRONT = 0.030f;		// the width of the foam at its front,
	static constexpr float FRONT_FOAM = 0.85f;	// how white that is,
	static constexpr float FRONT_LACE = 0.45f;	// how thick the threads behind it are
	static constexpr float LOBES = 0.35f;		// and how far lobes a cell wide run ahead of the rest.

	// At a steep bank.
	static constexpr float BREAK_REACH = 0.62f;	// How far the foam jumps back
	static constexpr float BREAK_TIME = 1.1f;	// and for how long.
	static constexpr float BREAK_FOAM = 0.90f;

	// The algae of open water belong to banks and bends.
	static constexpr float ALGAE_NEAR = 2.0f;	// From here on they thin out,
	static constexpr float ALGAE_FAR = 5.0f;	// until here,
	static constexpr float ALGAE_LESS = 0.55f;	// by this much of their share,
	static constexpr float ALGAE_PATCH = 5.0f;	// in patches this many cells wide.
};

/// The share of surf by a water cell's class (waterbody.h: from water about 8 cells wide on, whole from 12) and how long
/// and thin its body is (0 round .. 1; a river, however wide, has none). in_channel: the cell belongs to a river's run.
inline float Wide_Share(float water_class, float shape, bool in_channel)
{
	if (in_channel) {
		return 0.0f;
	}
	auto const step = [](float a, float b, float x) {
		float const t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	};
	return step(0.60f, 0.76f, water_class) * (1.0f - step(0.35f, 0.70f, shape));
}


inline uint8_t Distance_Byte(float cells)
{
	return uint8_t(std::lround((std::clamp(cells, -LAND, SEA) + LAND) * (255.0f / (LAND + SEA))));
}


inline float Distance_Of(uint8_t value)
{
	return float(value) * ((LAND + SEA) / 255.0f) - LAND;
}


/// <summary>
/// Writes the field of an n by n map into out: SUB x SUB texels a cell, four bytes each: how far the texel lies from the
/// water's edge (Distance_Byte; water positive), the share of wide water, how steep the nearest bank is, and 0. mask holds
/// MASK_SUB x MASK_SUB texels a cell, 1 on water; a cell with 0 in on_map is neither land nor water, so the sea runs on past
/// the map's rim. wide (0..255) is a value of the water cells and those round them; steep (0..255) one of the cells with
/// land. The edge lies shift cells further inland than the mask has it, at a steep bank steep_shift.
/// When dirty_y0 >= 0 and out already holds an n * SUB square field, only cell rows within the reach of dirty_y0..dirty_y1
/// are recomputed; run_rows(count, min_per_part, fn) runs fn(begin, end) over contiguous row bands (serial or parallel).
/// </summary>
template <typename RunRows>
inline void Build_Banded(int n, uint8_t const * mask, uint8_t const * on_map, uint8_t const * wide, uint8_t const * steep, float shift, float steep_shift, std::vector<uint8_t> & out, int dirty_y0, int dirty_y1, RunRows && run_rows, int * out_row0 = nullptr, int * out_row1 = nullptr)
{
	int const mask_n = n * MASK_SUB;
	int const out_n = n * SUB;
	int const reach = (WINDOW + MASK_SUB - 1) / MASK_SUB;		// Cells round an edge that lie within the window.
	auto const cell_at = [n](int x, int y) { return size_t(x) + size_t(y) * size_t(n); };

	bool const partial = (dirty_y0 >= 0 && dirty_y1 >= dirty_y0 && out.size() == size_t(out_n) * size_t(out_n) * 4u);
	// Partial rebuild: expand by reach (WINDOW) + 2 (steep neighbor check) + 1 (3x3 smooth) for bit-identical rows.
	int const out_cy0 = partial ? std::max(dirty_y0 - reach - 3, 0) : 0;
	int const out_cy1 = partial ? std::min(dirty_y1 + reach + 3, n - 1) : (n - 1);
	int const dist_cy0 = partial ? std::max(out_cy0 - 1, 0) : 0;
	int const dist_cy1 = partial ? std::min(out_cy1 + 1, n - 1) : (n - 1);
	if (out_row0 != nullptr) {
		*out_row0 = out_cy0;
	}
	if (out_row1 != nullptr) {
		*out_row1 = out_cy1;
	}

	int const edge_y0 = partial ? std::max(dist_cy0 - reach - 1, 0) : 0;
	int const edge_y1 = partial ? std::min(dist_cy1 + reach, n - 1) : (n - 1);
	int const wet_y0 = edge_y0;
	int const wet_y1 = std::min(edge_y1 + 1, n - 1);

	// Per cell: 0 no water, 16 nothing but water; then which cells lie near an edge.
	std::vector<uint8_t> wet(size_t(n) * size_t(n), 0);
	for (int y = wet_y0 * MASK_SUB; y < (wet_y1 + 1) * MASK_SUB; ++y) {
		uint8_t const * const row = mask + size_t(y) * size_t(mask_n);
		uint8_t * const cells = &wet[cell_at(0, y / MASK_SUB)];
		for (int x = 0; x < mask_n; ++x) {
			cells[x / MASK_SUB] = uint8_t(cells[x / MASK_SUB] + (row[x] != 0 ? 1 : 0));
		}
	}
	std::vector<uint8_t> close(size_t(n) * size_t(n), 0);
	int x0 = n, y0 = n, x1 = -1, y1 = -1;
	for (int y = edge_y0; y <= edge_y1; ++y) {
		for (int x = 0; x < n; ++x) {
			uint8_t const here = wet[cell_at(x, y)];
			if (on_map[cell_at(x, y)] == 0) {
				continue;
			}
			bool const edge = (here != 0 && here != 16)
				|| (x + 1 < n && on_map[cell_at(x + 1, y)] != 0 && wet[cell_at(x + 1, y)] != here)
				|| (y + 1 < n && on_map[cell_at(x, y + 1)] != 0 && wet[cell_at(x, y + 1)] != here);
			if (edge) {
				x0 = std::min(x0, x);
				y0 = std::min(y0, y);
				x1 = std::max(x1, x);
				y1 = std::max(y1, y);
				for (int k = std::max(x - reach, 0); k <= std::min(x + reach + 1, n - 1); ++k) {
					close[cell_at(k, y)] = 1;
				}
			}
		}
	}
	std::vector<uint8_t> along(close);
	for (int y = dist_cy0; y <= dist_cy1 && x1 >= 0; ++y) {
		for (int k = std::max(y - reach - 1, edge_y0); k <= std::min(y + reach, edge_y1); ++k) {
			for (int x = std::max(x0 - reach, 0); k != y && x <= std::min(x1 + reach + 1, n - 1); ++x) {
				close[cell_at(x, y)] |= along[cell_at(x, k)];
			}
		}
	}

	int const dist_ty0 = dist_cy0 * SUB;
	int const dist_ty1 = (dist_cy1 + 1) * SUB;
	int const dist_rows = dist_ty1 - dist_ty0;
	std::vector<float> distance(size_t(out_n) * size_t(dist_rows), 0.0f);
	std::vector<float> bank(size_t(out_n) * size_t(dist_rows), 0.0f);
	for (int y = dist_ty0; y < dist_ty1; ++y) {
		float * const drow = &distance[size_t(y - dist_ty0) * size_t(out_n)];
		for (int x = 0; x < out_n; ++x) {
			size_t const cell = cell_at(x / SUB, y / SUB);
			drow[x] = (wet[cell] != 0 || on_map[cell] == 0) ? SEA : -LAND;
		}
	}
	if (x1 >= 0) {
		x0 = std::max(x0 - reach, 0);
		y0 = std::max(y0 - reach, dist_cy0);
		x1 = std::min(x1 + reach + 1, n - 1);
		y1 = std::min(y1 + reach + 1, dist_cy1);
	}
	if (x1 >= 0 && y1 >= y0) {
		/*
		 * Along each row of the mask: how many texels right of a column's middle (which lies between two texels) the nearest land
		 * and the nearest water lie, -1 the one to the left of it. NONE: none within the window.
		 */
		constexpr int8_t NONE = 127;
		int const columns = (x1 - x0 + 1) * SUB;
		int const left_end = std::max(x0 * MASK_SUB - WINDOW, 0);
		int const right_end = std::min((x1 + 1) * MASK_SUB + WINDOW, mask_n);
		int const row0 = std::max(y0 * MASK_SUB - WINDOW, 0);
		int const row1 = std::min((y1 + 1) * MASK_SUB + WINDOW, mask_n);
		std::vector<int8_t> to_other[2];
		for (std::vector<int8_t> & side : to_other) {
			side.assign(size_t(columns) * size_t(row1 - row0), NONE);
		}
		run_rows(row1 - row0, 32, [&](int r_begin, int r_end) {
			std::vector<int> after(size_t(right_end - left_end) * 2u);
			for (int y = row0 + r_begin; y < row0 + r_end; ++y) {
				uint8_t const * const row = mask + size_t(y) * size_t(mask_n);
				uint8_t const * const valid = on_map + cell_at(0, y / MASK_SUB);
				int last[2] = { mask_n + WINDOW * 2, mask_n + WINDOW * 2 };
				for (int x = right_end - 1; x >= left_end; --x) {
					if (valid[x / MASK_SUB] != 0) {
						last[row[x] != 0 ? 1 : 0] = x;
					}
					after[size_t(x - left_end) * 2u] = last[0];
					after[size_t(x - left_end) * 2u + 1u] = last[1];
				}
				last[0] = last[1] = -WINDOW * 2;
				for (int x = left_end; x < (x1 + 1) * MASK_SUB; ++x) {
					if ((x & 1) != 0 && x >= x0 * MASK_SUB) {
						for (int k = 0; k < 2; ++k) {
							int const right = after[size_t(x - left_end) * 2u + size_t(k)] - x;
							int const left = last[k] - x;
							int const offset = (right <= -1 - left) ? right : left;
							to_other[k][size_t(x / 2 - x0 * SUB) + size_t(y - row0) * size_t(columns)] = (offset >= -WINDOW && offset < WINDOW) ? int8_t(offset) : NONE;
						}
					}
					if (valid[x / MASK_SUB] != 0) {
						last[row[x] != 0 ? 1 : 0] = x;
					}
				}
			}
		});

		int const search_y0 = y0 * SUB;
		int const search_rows = (y1 - y0 + 1) * SUB;
		run_rows(search_rows, 16, [&](int r_begin, int r_end) {
			for (int y = search_y0 + r_begin; y < search_y0 + r_end; ++y) {
				for (int x = x0 * SUB; x < (x1 + 1) * SUB; ++x) {
					size_t const cell = cell_at(x / SUB, y / SUB);
					if (close[cell] == 0 || on_map[cell] == 0) {
						continue;
					}
					int const mx = x * 2;		// The texel's middle is the corner between the mask's texels mx, mx + 1 and my, my + 1.
					int const my = y * 2;
					int parts = 0;
					for (int k = 0; k < 4; ++k) {
						parts += mask[size_t(mx + k % 2) + size_t(my + k / 2) * size_t(mask_n)] != 0 ? 1 : 0;
					}
					bool const water = parts >= 2;
					std::vector<int8_t> const & other = to_other[water ? 0 : 1];
					int best = 4 * WINDOW * WINDOW;		// Twice the distance in the mask's texels, squared.
					int best_x = -1;
					int best_y = -1;
					for (int k = 0; k < WINDOW && (2 * k + 1) * (2 * k + 1) < best; ++k) {
						for (int side = 0; side < 2; ++side) {
							int const ry = (side == 0) ? my + 1 + k : my - k;
							if (ry < row0 || ry >= row1) {
								continue;
							}
							int const offset = other[size_t(x - x0 * SUB) + size_t(ry - row0) * size_t(columns)];
							int const d = (2 * offset + 1) * (2 * offset + 1) + (2 * k + 1) * (2 * k + 1);
							if (offset != NONE && d < best) {
								best = d;
								best_x = mx + 1 + offset;
								best_y = ry;
							}
						}
					}
					size_t const at = size_t(x) + size_t(y - dist_ty0) * size_t(out_n);
					float const away = (best_x >= 0) ? std::max((std::sqrt(float(best)) - 1.0f) * (0.5f / float(MASK_SUB)), 0.0f) : float(WINDOW) / float(MASK_SUB);
					bank[at] = !water ? float(steep[cell]) : ((best_x >= 0) ? float(steep[cell_at(best_x / MASK_SUB, best_y / MASK_SUB)]) : 0.0f);
					distance[at] = (water ? away : -away) + shift + (steep_shift - shift) * bank[at] * (1.0f / 255.0f);
				}
			}
		});
	}

	// The mask's steps are a quarter of a cell: a soft mean over a cell rounds them off.
	if (!partial) {
		out.assign(size_t(out_n) * size_t(out_n) * 4u, 0);
	}
	int const out_ty0 = out_cy0 * SUB;
	int const out_ty1 = (out_cy1 + 1) * SUB;
	run_rows(out_ty1 - out_ty0, 32, [&](int r_begin, int r_end) {
		for (int y = out_ty0 + r_begin; y < out_ty0 + r_end; ++y) {
			for (int x = 0; x < out_n; ++x) {
				size_t const at_out = size_t(x) + size_t(y) * size_t(out_n);
				size_t const at_d = size_t(x) + size_t(y - dist_ty0) * size_t(out_n);
				size_t const cell = cell_at(x / SUB, y / SUB);
				float sum = distance[at_d];
				float hard = bank[at_d];
				if (close[cell] != 0) {
					sum = 0.0f;
					hard = 0.0f;
					for (int k = 0; k < 9; ++k) {
						int const dx = k % 3 - 1;
						int const dy = k / 3 - 1;
						int const ny = std::clamp(y + dy, 0, out_n - 1);
						size_t const j = size_t(std::clamp(x + dx, 0, out_n - 1)) + size_t(ny - dist_ty0) * size_t(out_n);
						float const w = float((2 - std::abs(dx)) * (2 - std::abs(dy))) * (1.0f / 16.0f);
						sum += distance[j] * w;
						hard += bank[j] * w;
					}
				}
				out[at_out * 4u] = Distance_Byte(sum);
				out[at_out * 4u + 1u] = wide[cell];
				out[at_out * 4u + 2u] = uint8_t(std::clamp(hard + 0.5f, 0.0f, 255.0f));
				out[at_out * 4u + 3u] = 0;
			}
		}
	});
}


inline void Build(int n, uint8_t const * mask, uint8_t const * on_map, uint8_t const * wide, uint8_t const * steep, float shift, float steep_shift, std::vector<uint8_t> & out)
{
	Build_Banded(n, mask, on_map, wide, steep, shift, steep_shift, out, -1, -1,
		[](int rows, int /*min_rows*/, auto && fn) {
			if (rows > 0) {
				fn(0, rows);
			}
		});
}


constexpr int PARAM_ROWS = 10;

/// The shader's numbers (u_surf in water_surf.sh). on: 0 without any surf.
inline void Fill_Params(float on, float * out)
{
	float const rows[PARAM_ROWS * 4] = {
		on, Look::SPACING, Look::SWELL, LAND + SEA,
		Look::START, Look::WHOLE, Look::FOAM, LAND,
		Look::CREST, Look::TRAIL, Look::LACE, Look::BEND,
		Look::SAND, Look::COBBLES, Look::BANK, Look::UNEVEN,
		Look::RISE / Look::PERIOD, Look::FALL / Look::PERIOD, Look::DRY / Look::PERIOD, Look::BREAK_TIME / Look::PERIOD,
		Look::DARK, Look::RICH, Look::SHINE, Look::FILM,
		Look::FRONT, Look::FRONT_FOAM, Look::BREAK_REACH, Look::BREAK_FOAM,
		Look::ALGAE_NEAR, Look::ALGAE_FAR, Look::ALGAE_LESS, 1.0f / Look::ALGAE_PATCH,
		Look::WEB, Look::BROKEN, Look::LOBES, Look::FRONT_LACE,
		Look::BETWEEN, Look::BESIDE, Look::YOUNG, Look::FROTH,
	};
	std::copy(rows, rows + PARAM_ROWS * 4, out);
}

}	// namespace WaterSurf
