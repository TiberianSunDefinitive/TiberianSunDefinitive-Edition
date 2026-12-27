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
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * How near the Tiberium is, per cell (gputerrain.cpp Tib_Build_Field). Pure, so a test can run it. Presentation only.
 */
namespace TibField {

// The rows whose nearness a change in rows first .. last can alter.
inline void Reached_Rows(int n, float reach, int first, int last, int & y0, int & y1)
{
	int const r = int(std::ceil(reach));
	y0 = std::max(first - r, 0);
	y1 = std::min(last + r, n - 1);
}

/*
 * Writes the R channel of rows y0 .. y1 of an n x n RGBA8 field: 1 - d / reach of the nearest cell whose bit 0 is set, 0
 * beyond reach.
 */
inline void Nearness(uint8_t const * bits, uint8_t * field, int n, float reach, int y0, int y1)
{
	int const r = int(std::ceil(reach));
	int const w = 2 * r + 1;
	std::vector<uint8_t> kernel(size_t(w) * size_t(w), 0);
	for (int dy = -r; dy <= r; ++dy) {
		for (int dx = -r; dx <= r; ++dx) {
			float const d = std::sqrt(float(dx * dx + dy * dy));
			kernel[size_t(dx + r) + size_t(dy + r) * size_t(w)] = (d < reach) ? uint8_t((1.0f - d / reach) * 255.0f + 0.5f) : uint8_t(0);
		}
	}
	for (size_t i = size_t(y0) * size_t(n); i < size_t(y1 + 1) * size_t(n); ++i) {
		field[i * 4u] = 0;
	}
	for (int y = std::max(y0 - r, 0); y <= std::min(y1 + r, n - 1); ++y) {
		for (int x = 0; x < n; ++x) {
			if ((bits[size_t(x) + size_t(y) * size_t(n)] & 1u) == 0) {
				continue;
			}
			for (int ny = std::max(y - r, y0); ny <= std::min(y + r, y1); ++ny) {
				for (int nx = std::max(x - r, 0); nx <= std::min(x + r, n - 1); ++nx) {
					uint8_t const k = kernel[size_t(nx - x + r) + size_t(ny - y + r) * size_t(w)];
					uint8_t & dst = field[(size_t(nx) + size_t(ny) * size_t(n)) * 4u];
					dst = std::max(dst, k);
				}
			}
		}
	}
}

}	// namespace TibField
