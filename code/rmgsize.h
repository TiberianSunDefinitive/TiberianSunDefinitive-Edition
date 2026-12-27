/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's WIDTH and HEIGHT steps, and how the content of a map past the first four
// steps grows with its area. Integer arithmetic only, so every machine generates the same map.

#pragma once

#include <algorithm>

namespace RMGSize {

// Small to Extra large: sides that depend on the player count (MapGeneratorClass::Init_Map).
constexpr int CLASSIC_STEPS = 4;

// Huge, Gigantic, Colossal: the playable side, whatever the player count.
constexpr int FIXED_SIDES[] = {230, 350, 480};
constexpr int STEPS = CLASSIC_STEPS + 3;

// [Map] Size= is this much wider and taller than the playable area.
constexpr int FRAME_WIDTH = 4;
constexpr int FRAME_HEIGHT = 12;

// Most width plus height a map may have: its file writes a cell as Y * 1000 + X.
constexpr int SIZE_SUM_MAX = 999;

constexpr bool Is_Fixed(int setting)
{
	return(setting >= CLASSIC_STEPS);
}


constexpr int Fixed_Side(int setting)
{
	return(FIXED_SIDES[std::clamp(setting, CLASSIC_STEPS, STEPS - 1) - CLASSIC_STEPS]);
}


// How many steps, from Small on, a cell grid of the given width holds when both sides are set to the largest.
constexpr int Fitting_Steps(int grid_width)
{
	int const limit = std::min(grid_width - 1, SIZE_SUM_MAX);
	int steps = CLASSIC_STEPS;
	while (steps < STEPS && 2 * Fixed_Side(steps) + FRAME_WIDTH + FRAME_HEIGHT <= limit) {
		steps++;
	}
	return(steps);
}


constexpr int Clamp_Step(int setting, int steps)
{
	return(std::clamp(setting, 0, steps - 1));
}


// Do the fixes that change what a seed builds apply to a map of these two steps? They do on every size since
// RMG_OUTPUT_REVISION 11 (mapgen.h). With this constant at false the first four steps build the maps of revision 10,
// which shows that a change to the generator touches nothing but its fixes.
constexpr bool MEND_CLASSIC_STEPS = true;

constexpr bool Mended(int width, int height)
{
	return(MEND_CLASSIC_STEPS || Is_Fixed(width) || Is_Fixed(height));
}


// The largest map of the first four steps. Content counts are made for it and below, and grow past it.
constexpr int REFERENCE_CELLS = 175 * 175;

constexpr int Scaled(int count, int cells)
{
	if (cells <= REFERENCE_CELLS) return(count);
	return((int)(((long long)count * cells + REFERENCE_CELLS / 2) / REFERENCE_CELLS));
}


// How many players' worth of Tiberium fields a map past the first four steps gets beyond its players, so that a few
// players on a large map find fields away from home.
constexpr int Extra_Field_Starts(int starts)
{
	return(std::max(0, (8 - starts) / 2));
}


constexpr int REFERENCE_SIDE = 175;

// Rivers a map tries for: one up to the reference side, then more as a side gets longer.
constexpr int Rivers(int width, int height)
{
	int const side = std::max(width, height);
	return(side <= REFERENCE_SIDE ? 1 : (3 * side + REFERENCE_SIDE) / (2 * REFERENCE_SIDE));
}


// Lakes a map tries for. They share the map's water between them, so each is as large as the one of a smaller map.
constexpr int Lakes(int width, int height)
{
	return(Scaled(1, width * height));
}


// The chance at each cell that a river ends in a lake is this many times smaller, so that it reaches as far across a long map.
constexpr double River_Stretch(int width, int height)
{
	return(std::max(1.0, (double)std::max(width, height) / REFERENCE_SIDE));
}

}
