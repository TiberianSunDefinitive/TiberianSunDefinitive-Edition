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
// (FootClass::Search_For_Tiberium_Valued). The kind of Tiberium decides first: the kind with the higher
// credit value per bail wins at any distance within reach. Among cells of one kind the shorter trip wins,
// measured along the real driving path. How much Tiberium a cell or its neighbours hold does not count.
namespace HarvestKind
{
	constexpr int KIND_MAX = 1023;
	constexpr int TRIP_MAX = 0xFFFFF;


	// Lower is better. kind_value is the kind's CreditValue; trip is in tenths of a cell.
	constexpr int Score(int kind_value, int trip)
	{
		int const kind = kind_value < 0 ? 0 : (kind_value > KIND_MAX ? KIND_MAX : kind_value);
		int const leg = trip < 0 ? 0 : (trip > TRIP_MAX ? TRIP_MAX : trip);
		return(((KIND_MAX - kind) << 20) | leg);
	}
}
