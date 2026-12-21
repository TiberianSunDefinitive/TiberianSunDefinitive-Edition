/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "action.hh"

namespace EmpRange {

inline constexpr bool Is_In_Range(int dx, int dy, int range_cells) noexcept
{
	if (range_cells < 0) {
		return false;
	}
	long long const d2 = static_cast<long long>(dx) * dx + static_cast<long long>(dy) * dy;
	long long const r2 = static_cast<long long>(range_cells) * range_cells;
	return d2 <= r2;
}

inline constexpr ActionType Resolve_Action(bool in_range, ActionType configured_action, ActionType out_of_range_action) noexcept
{
	if (in_range) {
		return (configured_action != ACTION_NONE) ? configured_action : ACTION_EMPULSE;
	}
	return (out_of_range_action != ACTION_NONE) ? out_of_range_action : ACTION_EMPULSE_RANGE;
}

}
