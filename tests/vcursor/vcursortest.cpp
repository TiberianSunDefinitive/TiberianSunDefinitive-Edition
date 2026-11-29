/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The frame-to-pose mapping of the HD repair pointers (vcursorlogic.h), against what MOUSE.SHP measures.

#include "vcursorlogic.h"

#include <cmath>
#include <cstdio>

using namespace VCursorLogic;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b, float tolerance)
{
	return std::fabs(a - b) <= tolerance;
}

int main()
{
	// Stock MOUSE.SHP 170 to 189: top-minus-bottom offset in px, divided by the 9.2 px extreme.
	float const stock_lean[20] = {9.0f, 8.7f, 7.2f, 5.3f, 2.8f, 0.0f, -3.0f, -5.3f, -7.7f, -8.6f,
		-9.5f, -8.6f, -7.1f, -5.4f, -3.1f, 0.0f, 2.8f, 5.2f, 7.1f, 9.1f};
	bool all = true;
	for (int phase = 0; phase < 20; phase++) {
		all = all && Near(Wrench_Lean(phase, 20) * 9.2f, stock_lean[phase], 0.9f);
	}
	Check(all, "the repair wrench's lean follows the 20 measured stock frames");
	Check(Near(Wrench_Lean(0, 20), 1.0f, 0.001f) && Near(Wrench_Lean(5, 20), 0.0f, 0.001f), "it starts leaning right and is upright at step 5");
	Check(Near(Wrench_Lean(10, 20), -1.0f, 0.001f) && Near(Wrench_Lean(15, 20), 0.0f, 0.001f), "it leans fully left at step 10 and is upright at 15");
	Check(Near(Wrench_Lean(20, 20), Wrench_Lean(0, 20), 0.001f), "the cycle is 20 steps, not a spin: only the lean changes sign");
	Check(Near(Wrench_Lean_Ground(0, 20), 0.0f, 0.001f) && Wrench_Lean_Ground(5, 20) < -0.99f && Wrench_Lean_Ground(15, 20) > 0.99f,
		"the ground repair pointer starts upright, leans left at 5 and right at 15");
	Check(Near(Wrench_Tilt_Degrees(1.0f), 33.0f, 0.01f) && Wrench_Tilt_Degrees(0.0f) == 0.0f, "full lean is the stock 33 degrees from vertical");
	Check(Near(Wrench_Width(0.0f), 0.5f, 0.001f) && Wrench_Width(1.0f) == 1.0f && Wrench_Width(2.0f) == 1.0f, "the wrench is half width upright and never wider than full");

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
