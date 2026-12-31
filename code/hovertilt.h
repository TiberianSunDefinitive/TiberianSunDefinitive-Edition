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
#include <cstdlib>

/*
 * How a hovering craft leans onto a slope as it settles and comes level as it rises: by its height over the ground alone, so nothing
 * jumps from one picture to the next and a pause or another game speed changes nothing. Drawing only: the locomotor's own matrix,
 * which shots start from, goes on being level or tilted. Pure maths, no engine types; unit-tested standalone.
 */
namespace HoverTilt
{
	constexpr float LEVEL_FROM = 64.0f;		// Leptons over the ground: from here on it rides level. A level hull's end would touch a ramp at 58.
	constexpr int PROBE = 40;				// The slope is taken from the ground's height this far to either side,
	constexpr int STEP_MOST = 50;			// and a greater difference is a cliff's edge.

	struct Slope
	{
		float Toward = 0.0f;	// Where the ground falls away to, radians counter-clockwise from east,
		float Angle = 0.0f;		// and how steeply.
	};

	inline float Share(float height)
	{
		return(1.0f - std::clamp(height / LEVEL_FROM, 0.0f, 1.0f));
	}

	// From how much higher the ground is on the east side than on the west, and on the south side than on the north, leptons.
	inline Slope Of_Ground(int east, int south)
	{
		Slope slope;
		if (std::abs(east) > STEP_MOST || std::abs(south) > STEP_MOST || (east == 0 && south == 0)) {
			return(slope);
		}
		float const x = -static_cast<float>(east) / static_cast<float>(2 * PROBE);
		float const y = static_cast<float>(south) / static_cast<float>(2 * PROBE);
		slope.Toward = std::atan2(y, x);
		slope.Angle = std::atan(std::hypot(x, y));
		return(slope);
	}
}
