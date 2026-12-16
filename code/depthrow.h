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
#include <cstring>
#include <vector>


/// <summary>
/// Returns `width` depth-shape bytes starting at (`x`, `y`), reading zero outside the
/// depth shape; a row not wholly inside it is returned from `row`.
/// </summary>
inline char const * Depth_Shape_Row(char const * base, int stride, int shapewidth, int shapeheight, int x, int y, int width, std::vector<char> & row)
{
	if (y >= 0 && y < shapeheight && x >= 0 && x + width <= shapewidth) {
		return(base + y * stride + x);
	}

	row.assign(std::max(width, 0), 0);
	if (y >= 0 && y < shapeheight) {
		int left = std::max(x, 0);
		int right = std::min(x + width, shapewidth);
		if (left < right) {
			std::memcpy(row.data() + (left - x), base + y * stride + left, right - left);
		}
	}
	return(row.data());
}
