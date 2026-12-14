/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// How a flame stream particle (ParticleClass::Fire_Motion_AI) meets rising ground. A ramp rises at most one height level
// per cell along each map axis (CellClass::Get_Height); a cliff is a jump of a level or more at a cell edge. The flame
// climbs a ramp and dies against a cliff face. Integer maths only: this is simulation state.
namespace FlameClimb
{
	// Does a step of (dx, dy) leptons, over which the ground rose by `rise` leptons, run into a cliff? Half a level of
	// slack covers height rounding and the half-level ramp pieces; a whole level more than the ramp could give is a cliff.
	constexpr bool Hits_Cliff(int rise, int dx, int dy, int level_leptons, int cell_leptons)
	{
		int const run = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
		return(rise > 0 && 2 * rise * cell_leptons > 2 * run * level_leptons + level_leptons * cell_leptons);
	}


	// The flame's height after a step it survives: lifted onto rising ground it would otherwise pass under.
	constexpr int Height_After(int z, int ground_before, int ground_after)
	{
		return((ground_after > ground_before && z < ground_after) ? ground_after : z);
	}
}
