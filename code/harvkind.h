/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// How a harvester with HarvesterAutoSeek ranks the fields within reach when it picks a new one
// (FootClass::Search_For_Tiberium_Valued). Within straight-line scan reach, the credit value
// per bail weights the effective driving trip (100 * trip / kind_value), so nearby blue beats
// green while a cliff detour can never defeat an ordinary nearby field. How much Tiberium a
// cell or its neighbours hold does not count.
namespace HarvestKind
{
	constexpr int KIND_MAX = 1023;
	constexpr int TRIP_MAX = 0xFFFFF;


	// Whether a measured driving distance (tenths of a cell) stays within a straight-line scan
	// radius (cells). Octile diagonals reach ~1.4x Chebyshev distance, so 14 tenths/cell rejects
	// cliff detours without cutting off reachable diagonal corners.
	constexpr bool Within_Reach(int walk_tenths, int rad_cells)
	{
		if (rad_cells <= 0) {
			return(walk_tenths == 0);
		}
		return(walk_tenths >= 0 && static_cast<long long>(walk_tenths) <= static_cast<long long>(rad_cells) * 14LL);
	}


	// Lower is better. kind_value is the kind's CreditValue; trip is in tenths of a cell.
	constexpr int Score(int kind_value, int trip)
	{
		int const kind = kind_value < 1 ? 1 : (kind_value > KIND_MAX ? KIND_MAX : kind_value);
		int const leg = trip < 0 ? 0 : (trip > TRIP_MAX ? TRIP_MAX : trip);
		return(static_cast<int>((static_cast<long long>(leg) * 100LL) / kind));
	}
}
