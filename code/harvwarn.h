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
#include <limits>

// Frame-based alert throttle for player harvester attack notifications (radar event + speech).
// Stored purely outside simulation CRC/save state and reset on scenario clear.
namespace HarvesterWarning
{
	inline constexpr double FRAMES_PER_MINUTE = 900.0; // Matches TICKS_PER_MINUTE (15 * 60).
	inline long LastFrame = -1;

	inline void Reset(void)
	{
		LastFrame = -1;
	}

	inline int Throttle_Frames(double throttle_minutes)
	{
		if (throttle_minutes <= 0.0 || !std::isfinite(throttle_minutes)) {
			return(0);
		}
		double const scaled = throttle_minutes * FRAMES_PER_MINUTE;
		if (scaled >= static_cast<double>(std::numeric_limits<int>::max())) {
			return(std::numeric_limits<int>::max());
		}
		long long const frames = std::llround(scaled);
		return((frames <= 0) ? 0 : static_cast<int>(frames));
	}

	inline bool Should_Alert(long frame, double throttle_minutes)
	{
		int const cooldown = Throttle_Frames(throttle_minutes);
		if (cooldown <= 0) {
			return(true);
		}
		// Safeguard across scenario reloads/tests when Frame restarts below LastFrame.
		if (LastFrame >= 0 && frame < LastFrame) {
			LastFrame = -1;
		}
		return(LastFrame < 0 || (frame - LastFrame) >= cooldown);
	}

	inline void Record_Alert(long frame)
	{
		LastFrame = frame;
	}
}
