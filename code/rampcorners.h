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
 * The four corner heights of each ramp (RampType, ramp.hh), in height levels above the cell's
 * Height, in the order top, right, bottom, left: the top corners of cells (x, y), (x + 1, y),
 * (x + 1, y + 1) and (x, y + 1). Header only, with no engine includes, so tests can use it.
 */
namespace RampCorners
{
	int const COUNT = 21;
	int const CORNERS = 4;

	inline constexpr unsigned char Levels[COUNT][CORNERS] = {
		{ 0, 0, 0, 0 },		// RAMP_NONE

		{ 0, 1, 1, 0 },		// Standard (two corners high).
		{ 0, 0, 1, 1 },
		{ 1, 0, 0, 1 },
		{ 1, 1, 0, 0 },

		{ 0, 0, 1, 0 },		// Outside corners (one corner high).
		{ 0, 0, 0, 1 },
		{ 1, 0, 0, 0 },
		{ 0, 1, 0, 0 },

		{ 0, 1, 1, 1 },		// Inside corners (three corners high).
		{ 1, 0, 1, 1 },
		{ 1, 1, 0, 1 },
		{ 1, 1, 1, 0 },

		{ 0, 1, 2, 1 },		// Steep (one corner double high).
		{ 1, 0, 1, 2 },
		{ 2, 1, 0, 1 },
		{ 1, 2, 1, 0 },

		{ 0, 1, 0, 1 },		// Double ramps (two corners high, alternating).
		{ 1, 0, 1, 0 },
		{ 0, 1, 0, 1 },
		{ 1, 0, 1, 0 },
	};

	// The first corner of a ramp, in levels; a ramp number outside the table counts as flat.
	inline int First(int ramp)
	{
		if (ramp < 0 || ramp >= COUNT) {
			return(0);
		}
		return(Levels[ramp][0]);
	}
}
