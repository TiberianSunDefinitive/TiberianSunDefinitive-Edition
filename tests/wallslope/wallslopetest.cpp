/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Walls drawn along sloped ground (wallslope.h).

#include "wallslope.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.001f);
}


int const W = 48;		// The tile width the engine uses (ISO_TILE_PIXEL_W).

}


int main()
{
	using namespace WallSlope;

	// Ground rising one level toward +X across the cell (RAMP_WEST: the eastern corners high).
	auto rises_x = [](float u, float) { return(u); };
	int const along_x = ARM_PLUS_X | ARM_MINUS_X;
	int const along_y = ARM_PLUS_Y | ARM_MINUS_Y;

	Check(Near(Lift(along_x, 0, W, rises_x), 0.5f), "run up the slope: the centre stands half a level up");
	Check(Near(Lift(along_x, W / 4, W, rises_x), 1.0f), "run up the slope: the high end meets the high edge");
	Check(Near(Lift(along_x, -W / 4, W, rises_x), 0.0f), "run up the slope: the low end meets the low edge");
	Check(Near(Lift(along_x, W / 8, W, rises_x), 0.75f), "run up the slope: halfway along the arm, three quarters");
	Check(Near(Lift(along_x, W, W, rises_x), 1.0f), "a column past the arm's end keeps the edge height");
	Check(Near(Lift(along_x, -W, W, rises_x), 0.0f), "and on the low side too");

	Check(Near(Lift(along_y, W / 4, W, rises_x), 0.5f), "run along the contour: level all the way, upper right");
	Check(Near(Lift(along_y, -W / 4, W, rises_x), 0.5f), "run along the contour: level all the way, lower left");

	Check(Near(Lift(ARM_PLUS_X | ARM_MINUS_Y, W / 4, W, rises_x), 0.75f), "two arms over one column: their mean");
	Check(Near(Lift(0, W / 4, W, rises_x), 0.5f), "a lone post takes the centre");
	Check(Near(Lift(ARM_PLUS_X, -W / 4, W, rises_x), 0.5f), "a side without an arm takes the centre");

	// A run crossing from one ramp cell to the next: the end of one arm meets the start of the neighbour's.
	auto next_cell = [](float u, float) { return(1.0f + u); };
	Check(Near(Lift(along_x, W / 4, W, rises_x), Lift(along_x, -W / 4, W, next_cell)), "two ramp cells in a row close without a step");

	// A flat neighbour one level up at +X: its wall stands at 1, as the ramp's high end does.
	auto flat_up = [](float, float) { return(1.0f); };
	Check(Near(Lift(along_x, W / 4, W, rises_x), Lift(along_x, -W / 4, W, flat_up)), "the slope meets a flat neighbour at the shared edge");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
