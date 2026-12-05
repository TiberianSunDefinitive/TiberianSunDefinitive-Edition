/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Sizes of the GPU light pass that follow what a frame holds (gpulight.cpp, tactical.cpp). Pure arithmetic, no
 * engine state: tests/lightgrow.
 */

#include <algorithm>

namespace LightGrow {

/*
 * Rows the light data texture must hold for a frame that stages `staged` rows when it holds `held`: unchanged while
 * the frame fits, else doubled from `first` until it does, never more than `limit` (the device's largest texture).
 * It never shrinks.
 */
constexpr int Data_Rows(int held, int staged, int first, int limit)
{
	if (held >= staged && held > 0) {
		return held;
	}
	int rows = (held > first) ? held : first;
	while (rows < staged && rows < limit) {
		rows *= 2;
	}
	return (rows < limit) ? rows : limit;
}

/*
 * Rows a wall section's art stands above the ground at its cell's far edge. Its frames are drawn with the cell's
 * centre at `centre_row` of the canvas and the tallest frame starts at `top_row`; the far edge's middle lies
 * `edge_rows` above the centre. Between `least` and `most`; `fallback` when no frame has pixels (top_row < 0).
 */
constexpr int Wall_Rows(int centre_row, int top_row, int edge_rows, int least, int most, int fallback)
{
	if (top_row < 0) {
		return fallback;
	}
	return std::clamp(centre_row - top_row - edge_rows, least, most);
}

}	// namespace LightGrow
