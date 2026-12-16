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

// How far a burrowing unit travels underground each frame, kept free of game state so it can be tested.
namespace BurrowSpeed
{
	/// The distance in leptons every burrower covers per frame when its type sets neither key.
	inline constexpr int DEFAULT_STEP = 19;

	/// The farthest a burrower may go per frame: one cell.
	inline constexpr int MAX_STEP = 256;

	/// <param name="burrow">BurrowSpeed= on the scale of the surface speed; zero or less when unset.</param>
	/// <param name="modifier">BurrowSpeedModifier=; zero or less when unset.</param>
	/// <param name="surface">The type's surface speed.</param>
	/// <returns>The step in leptons. With both keys set, the faster one counts.</returns>
	inline int Step(int burrow, double modifier, int surface)
	{
		if (burrow <= 0 && modifier <= 0.0) {
			return(DEFAULT_STEP);
		}
		int const scaled = modifier > 0.0 ? (int)std::min(modifier * surface, (double)MAX_STEP) : 0;
		return(std::clamp(std::max(burrow, scaled), 1, MAX_STEP));
	}
}
