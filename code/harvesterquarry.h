/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace HarvesterQuarry {

inline constexpr int QUARRY_INDEX = 10;

constexpr bool Is_Only_Harvesters(int quarry)
{
	return(quarry == QUARRY_INDEX);
}

constexpr bool Accepts_Target(bool is_unit, bool is_harvester)
{
	return(is_unit && is_harvester);
}

}
