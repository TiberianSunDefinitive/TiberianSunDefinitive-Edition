/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Anti-air projectile proximity detonation rules (#318).

#pragma once

namespace AAProximity {

inline bool Should_Explode_Near_Target(
	bool is_anti_aircraft,
	bool has_target,
	bool target_is_aircraft,
	bool target_is_flying_capable_infantry,
	bool target_is_flying_capable_unit,
	int target_height_agl,
	bool target_in_air,
	int distance_leptons,
	int cell_lepton)
{
	if (!is_anti_aircraft || !has_target || distance_leptons >= cell_lepton / 2) {
		return(false);
	}
	if (target_is_aircraft) {
		return(true);
	}
	if ((target_is_flying_capable_infantry || target_is_flying_capable_unit) && target_height_agl > 0) {
		return(true);
	}
	return(target_in_air);
}

}
