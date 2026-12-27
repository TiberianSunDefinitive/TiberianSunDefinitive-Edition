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
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

/*
 * The ambient darkening field (gputerrain.cpp Ao_Update_Field): how concave the occluder heights are round each cell. Pure, so
 * a test can run it. Presentation only.
 */
namespace AoField {

struct Field
{
	int N = 0;							// Cells a side; 0 before the first update.
	std::vector<uint16_t> Seen;			// The heights the field was made from.
	std::vector<float> Raw;
	std::vector<uint8_t> Out;			// 0 .. 255 per cell.
};

/*
 * Brings the field up to `heights` (n x n codes). Nothing outside rect (x0, y0, x1, y1, exclusive) has changed since the last
 * call. `steps` cells are searched each way, a rise of `rise` counts full, `to_leptons` scales a code. False when no height
 * changed; otherwise `changed` holds the cells whose value was made again (x0, y0, x1, y1, inclusive), all of them the first time.
 */
inline bool Update(Field & f, uint16_t const * heights, int n, int const rect[4], int steps, float rise, float to_leptons, int changed[4])
{
	size_t const row = size_t(n);
	bool const first = f.N != n;
	int const whole[4] = { 0, 0, n, n };
	if (first) {
		// Level ground gives 0, so only what differs from it is computed below.
		f.N = n;
		f.Seen.assign(row * row, 0);
		f.Raw.assign(row * row, 0.0f);
		f.Out.assign(row * row, 0);
		rect = whole;
	}
	int x0 = n, y0 = n, x1 = -1, y1 = -1;
	for (int y = rect[1]; y < rect[3]; ++y) {
		uint16_t const * const a = heights + size_t(y) * row;
		uint16_t * const b = f.Seen.data() + size_t(y) * row;
		size_t const bytes = size_t(rect[2] - rect[0]) * sizeof(uint16_t);
		if (rect[2] <= rect[0] || std::memcmp(a + rect[0], b + rect[0], bytes) == 0) {
			continue;
		}
		int lo = rect[0];
		int hi = rect[2] - 1;
		while (a[lo] == b[lo]) ++lo;
		while (a[hi] == b[hi]) --hi;
		std::memcpy(b + rect[0], a + rect[0], bytes);
		x0 = std::min(x0, lo);
		x1 = std::max(x1, hi);
		y0 = std::min(y0, y);
		y1 = std::max(y1, y);
	}
	changed[0] = changed[1] = 0;
	changed[2] = changed[3] = n - 1;
	if (x1 < x0) {
		return first;
	}
	// Raw values around the change, then the blur one cell further.
	int const rx0 = std::max(0, x0 - steps), ry0 = std::max(0, y0 - steps);
	int const rx1 = std::min(n - 1, x1 + steps), ry1 = std::min(n - 1, y1 + steps);
	auto h_at = [&](int x, int y) {
		x = std::clamp(x, 0, n - 1);
		y = std::clamp(y, 0, n - 1);
		return float(f.Seen[size_t(y) * row + size_t(x)]) * to_leptons;
	};
	static int const axes[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
	for (int y = ry0; y <= ry1; ++y) {
		for (int x = rx0; x <= rx1; ++x) {
			float const hc = h_at(x, y);
			float sum = 0.0f;
			for (int a = 0; a < 4; ++a) {
				float const len = (axes[a][0] != 0 && axes[a][1] != 0) ? 362.04f : 256.0f;
				float best = 0.0f;
				for (int r = 1; r <= steps; ++r) {
					float const c = (h_at(x + axes[a][0] * r, y + axes[a][1] * r) + h_at(x - axes[a][0] * r, y - axes[a][1] * r) - 2.0f * hc)
						/ (2.0f * float(r) * len);
					best = std::max(best, c);
				}
				sum += std::min(best / rise, 1.0f);
			}
			f.Raw[size_t(y) * row + size_t(x)] = 0.25f * sum;
		}
	}
	int const bx0 = std::max(0, rx0 - 1), by0 = std::max(0, ry0 - 1);
	int const bx1 = std::min(n - 1, rx1 + 1), by1 = std::min(n - 1, ry1 + 1);
	for (int y = by0; y <= by1; ++y) {
		for (int x = bx0; x <= bx1; ++x) {
			float s = 0.0f;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const xx = std::clamp(x + dx, 0, n - 1);
					int const yy = std::clamp(y + dy, 0, n - 1);
					s += f.Raw[size_t(yy) * row + size_t(xx)];
				}
			}
			f.Out[size_t(y) * row + size_t(x)] = uint8_t(std::clamp(s * (255.0f / 9.0f) + 0.5f, 0.0f, 255.0f));
		}
	}
	if (!first) {
		changed[0] = bx0;
		changed[1] = by0;
		changed[2] = bx1;
		changed[3] = by1;
	}
	return true;
}

}	// namespace AoField
