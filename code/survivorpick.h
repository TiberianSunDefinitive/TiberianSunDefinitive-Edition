/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The weighted crate pick, kept free of game state so it can be tested.
namespace SurvivorPick
{
	// Sum of the shares, counted as the stock crate table always has (raw values).
	constexpr int Total(int const * shares, int count)
	{
		int total = 0;
		for (int index = 0; index < count; index++) {
			total += shares[index];
		}
		return(total);
	}

	// The entry whose run of tickets holds the 1-based pick, or -1 when the pick lies past the total.
	// An entry with no share is never chosen, so a weapon the rules lack drops out of the draw.
	constexpr int Index(int const * shares, int count, int pick)
	{
		int running = 0;
		for (int index = 0; index < count; index++) {
			running += shares[index];
			if (pick <= running) {
				return(index);
			}
		}
		return(-1);
	}
}
