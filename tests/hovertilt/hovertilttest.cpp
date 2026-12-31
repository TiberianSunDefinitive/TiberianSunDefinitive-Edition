/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a hovering craft leans onto the slope below it.

#include "hovertilt.h"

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

}


int main()
{
	using namespace HoverTilt;

	Check(Share(0.0f) == 1.0f && Share(-5.0f) == 1.0f, "on the ground it lies on the slope");
	Check(Share(LEVEL_FROM) == 0.0f && Share(120.0f) == 0.0f, "from a certain height on it rides level");
	bool even = true;
	for (float h = 0.0f; h < 130.0f; h += 1.0f) {
		even = even && Share(h + 1.0f) <= Share(h) && Share(h) - Share(h + 1.0f) <= 1.01f / LEVEL_FROM;
	}
	Check(even, "between them it follows the height without a jump");

	Check(Of_Ground(0, 0).Angle == 0.0f, "flat ground has no slope");
	Check(Of_Ground(STEP_MOST + 1, 0).Angle == 0.0f && Of_Ground(0, -STEP_MOST - 1).Angle == 0.0f, "nor has the edge of a cliff");
	Slope const east = Of_Ground(-40, 0);
	Check(std::fabs(east.Toward) < 1.0e-5f && std::fabs(std::tan(east.Angle) - 0.5f) < 1.0e-4f, "lower in the east it leans to the east, as steeply as the ground");
	Slope const south = Of_Ground(0, -40);
	Check(std::fabs(south.Toward + 1.5707963f) < 1.0e-5f && std::fabs(south.Angle - east.Angle) < 1.0e-5f, "lower in the south it leans to the south");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
