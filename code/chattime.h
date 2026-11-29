/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// How long a player's chat line stays on the screen. System notices keep [AudioVisual] MessageDelay= (9 seconds
// at the rules' 0.6); chat gets double that, at least 12 seconds, and a long line a little more.
namespace ChatTime
{
	constexpr int MIN_SECONDS = 12;
	constexpr int LONG_AFTER = 60;			// Characters before a line counts as long.
	constexpr int CHARS_PER_EXTRA = 20;		// Each further block of this many characters adds a second.
	constexpr int MAX_EXTRA_SECONDS = 8;

	// The chat timeout in message list ticks, from the notice timeout, the line's length and the ticks in a second.
	constexpr int Timeout(int notice_ticks, int length, int ticks_per_second)
	{
		int const base = (notice_ticks * 2 > MIN_SECONDS * ticks_per_second) ? notice_ticks * 2 : MIN_SECONDS * ticks_per_second;
		int extra = (length > LONG_AFTER) ? (length - LONG_AFTER) / CHARS_PER_EXTRA : 0;
		if (extra > MAX_EXTRA_SECONDS) {
			extra = MAX_EXTRA_SECONDS;
		}
		return(base + extra * ticks_per_second);
	}
}
