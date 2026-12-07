/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Opening-truce (Siege) HUD countdown calculation, kept engine-free so
 * tests/siegetruce can verify countdown and expiry transitions directly.
 */
namespace TruceStatusLogic
{
	inline bool Evaluate(
		int truce_minutes,
		bool normal_game,
		long long clock_ms,
		int & seconds_left,
		int & total_seconds,
		bool & active,
		int & over_seconds)
	{
		seconds_left = 0;
		total_seconds = 0;
		active = false;
		over_seconds = 0;
		if (normal_game || truce_minutes <= 0) {
			return(false);
		}
		long long const total_ms = static_cast<long long>(truce_minutes) * 60000LL;
		total_seconds = truce_minutes * 60;
		if (clock_ms < total_ms) {
			active = true;
			seconds_left = static_cast<int>((total_ms - clock_ms + 999LL) / 1000LL);
		} else {
			active = false;
			over_seconds = static_cast<int>((clock_ms - total_ms) / 1000LL);
		}
		return(true);
	}
}
