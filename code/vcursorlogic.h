/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The motion of the HD repair pointers (vcursor.cpp), taken frame by frame from MOUSE.SHP so the
// wrench moves as the stock one does. The other HD pointers keep their own animations. Presentation
// only. The game still picks the frame and its timing; the functions here turn a frame's step (phase)
// in its animation (count steps) into a pose.

#pragma once

#include <cmath>

namespace VCursorLogic
{
	float const PI = 3.14159265f;

	// The repair wrench (MOUSE.SHP 170 to 189) leans up to the right, passes through vertical, leans up
	// to the left and returns: its top sits 9 px right of its bottom in step 0 and 9 px left in step 10.
	// Lean is -1 (full left) to 1 (full right); the stock lean is the cosine of the step's share of the cycle.
	inline float Wrench_Lean(int phase, int count)
	{
		return std::cos(2.0f * PI * (float)phase / (float)(count > 0 ? count : 1));
	}

	// The ground repair pointer (MOUSE.SHP 150 to 169) runs the same cycle a quarter turn later: it starts
	// upright, leans left first and is upright again at steps 10 and 19.
	inline float Wrench_Lean_Ground(int phase, int count)
	{
		return -std::sin(2.0f * PI * (float)phase / (float)(count > 0 ? count : 1));
	}

	// The lean as an angle in degrees: the stock wrench leans about 33 degrees from vertical at its extremes.
	float const WRENCH_MAX_TILT = 33.0f;

	inline float Wrench_Tilt_Degrees(float lean)
	{
		return lean * WRENCH_MAX_TILT;
	}

	// How wide the wrench's heads look: edge-on (4 px of 16) when upright, full when leaning.
	inline float Wrench_Width(float lean)
	{
		float const width = 0.5f + 0.5f * std::fabs(lean);
		return width > 1.0f ? 1.0f : width;
	}
}
