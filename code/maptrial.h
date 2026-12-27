/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// A marker file beside the preview cache counts the times preparing a map was started and never finished,
// so that such a map is left alone. Pure: no engine types. An empty path means there is no marker.
namespace MapTrial
{
	// Two, so that closing the game once during a batch does not mark a good map.
	int const UNFINISHED_MAX = 2;

	void Begin(char const * marker);		// Call before the map is loaded.
	void End(char const * marker);		// Call once the load has returned, whatever its result.
	bool Is_Blocked(char const * marker);
}
