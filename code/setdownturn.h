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

/*
 * A vehicle under a Carryall is turned with it and heads north the moment it is set down. That is the game's own and stays: only
 * the drawn hull, with whatever stands on it, turns from the heading it hung at to the real one, as fast as the machine turns.
 * Angles are the game's 16-bit ones, held signed. Pure maths, no engine types; unit-tested standalone.
 */
namespace SetDownTurn
{
	constexpr int FRESH_TICKS = 2;		// It appears on the ground this many ticks after it was last carried, at the most.
	constexpr int UNDER_WAY = 3;		// Once it moves off it comes round this many times as fast.
	constexpr int AIMING = 6;			// So does a turret that points elsewhere than ahead, by more than AHEAD: its shots go where it really aims.
	constexpr int AHEAD = 0x0600;

	// How far the drawn heading is from the real one as it touches the ground. A machine without a rate of turn (0) has none.
	inline int Start(unsigned short hung, unsigned short heads, int rate)
	{
		return((rate > 0) ? static_cast<short>(static_cast<unsigned short>(hung - heads)) : 0);
	}

	// And a tick later; the rate is what the machine turns in a tick.
	inline int Step(int left, int rate, bool moved)
	{
		int const by = std::max(rate, 1) * (moved ? UNDER_WAY : 1);
		return((left > 0) ? std::max(left - by, 0) : std::min(left + by, 0));
	}

	// The same for its turret, which is this far off the hull in the game.
	inline int Turret_Step(int left, int rate, bool moved, int off_hull)
	{
		return(Step(left, (off_hull > AHEAD || off_hull < -AHEAD) ? std::max(rate, 1) * AIMING : rate, moved));
	}
}
