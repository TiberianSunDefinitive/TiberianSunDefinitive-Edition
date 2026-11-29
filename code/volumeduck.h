/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Remembers the level a master volume had before the outermost duck, so a duck that is never
// undone by its own caller (a movie cut short when a match ends) can still be released.

#pragma once

struct VolumeDuck
{
	int Resting = -1;		// The level before the outermost duck, or -1 when nothing is ducked.

	// Scales the current level by percent and returns the new level. The first duck of a nest is remembered.
	int Duck(int current, int percent)
	{
		if (Resting < 0) {
			Resting = current;
		}
		int const level = (percent * current) / 100;
		return(level < 0 ? 0 : (level > 255 ? 255 : level));
	}

	// A level set outright: once it is back at or above the resting level, nothing is ducked any more.
	void Set(int level)
	{
		if (Resting >= 0 && level >= Resting) {
			Resting = -1;
		}
	}

	// The level to return to. Clears the duck.
	int Release(int current)
	{
		int const level = (Resting >= 0) ? Resting : current;
		Resting = -1;
		return(level);
	}
};
