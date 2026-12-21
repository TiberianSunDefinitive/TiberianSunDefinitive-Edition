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
#include <climits>

namespace AreaGuardEscort {

inline constexpr int UNSET = -1;
inline constexpr int LEPTONS_PER_CELL = 256;

constexpr int Cells_To_Leptons(int cells)
{
	if (cells <= 0) {
		return(UNSET);
	}
	return(std::min(cells, INT_MAX / LEPTONS_PER_CELL) * LEPTONS_PER_CELL);
}

constexpr int Leptons_To_Cells(int leptons)
{
	if (leptons <= 0) {
		return(UNSET);
	}
	return(leptons / LEPTONS_PER_CELL);
}

constexpr int Resolve_Range(int type_leptons, int rule_leptons)
{
	if (type_leptons > 0) {
		return(type_leptons);
	}
	if (rule_leptons > 0) {
		return(rule_leptons);
	}
	return(UNSET);
}

struct Decision {
	bool ReturnToArchive;
	bool ClearTarget;
};

// Decides whether an area-guarding unit returns to its guarded target or drops its attack target.
constexpr Decision Evaluate(
	bool is_cell_target,
	bool holding,
	bool is_firing,
	bool has_nav,
	bool has_target,
	int distance_to_archive,
	int stock_max_range,
	int type_escort,
	int rule_escort,
	int type_abandon,
	int rule_abandon)
{
	if (holding || is_firing || has_nav) {
		return(Decision{false, false});
	}

	int const escort = Resolve_Range(type_escort, rule_escort);
	int const abandon = Resolve_Range(type_abandon, rule_abandon);

	if (is_cell_target || (escort <= 0 && abandon <= 0)) {
		if (distance_to_archive > stock_max_range) {
			return(Decision{true, true});
		}
		return(Decision{false, false});
	}

	if (has_target) {
		if (abandon > 0 && distance_to_archive >= abandon) {
			return(Decision{true, true});
		}
		return(Decision{false, false});
	}

	if (escort > 0) {
		return(Decision{distance_to_archive >= escort, false});
	}
	return(Decision{distance_to_archive > stock_max_range, false});
}

}
