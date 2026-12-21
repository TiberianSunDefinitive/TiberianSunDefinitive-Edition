/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Water-restricted torpedo firing, target filtering, and forced-detonation rules (#308).

#pragma once

#include <cmath>
#include <cstdint>

namespace Torpedo {

enum class DetonationSnap {
	None,
	CellCenter,
	TargetCoord,
};

struct ForcedDetonationResult {
	bool Explode = false;
	DetonationSnap Snap = DetonationSnap::None;
};

inline bool Can_Fire_At_Land(bool is_torpedo, bool target_on_water)
{
	return(!is_torpedo || target_on_water);
}

inline bool Allows_Auto_Target(bool is_torpedo, bool target_on_water, bool in_team)
{
	return(!is_torpedo || target_on_water || in_team);
}

inline int Subcell_Center_Distance_2D(int x, int y, int cell_lepton_w, int cell_lepton_h)
{
	int const fx = x & (cell_lepton_w - 1);
	int const fy = y & (cell_lepton_h - 1);
	std::int64_t const dx = static_cast<std::int64_t>(fx) - (cell_lepton_w / 2);
	std::int64_t const dy = static_cast<std::int64_t>(fy) - (cell_lepton_h / 2);
	return(static_cast<int>(std::sqrt(static_cast<double>(dx * dx + dy * dy))));
}

inline ForcedDetonationResult Evaluate_Forced_Explosion(
	bool is_torpedo,
	bool land_is_water,
	bool is_bridge_here,
	int subcell_center_distance,
	bool has_cell_techno,
	bool cell_techno_is_ally,
	bool cell_techno_is_target,
	bool cell_techno_is_building,
	int distance_to_cell_techno,
	int cell_lepton_w)
{
	if (!is_torpedo) {
		return{};
	}

	if (!land_is_water
		|| is_bridge_here
		|| (subcell_center_distance < cell_lepton_w / 3 && has_cell_techno && !cell_techno_is_ally)) {
		return{true, is_bridge_here ? DetonationSnap::CellCenter : DetonationSnap::None};
	}

	if (has_cell_techno
		&& (cell_techno_is_target || (distance_to_cell_techno < cell_lepton_w * 2 && !cell_techno_is_ally))) {
		return{true, cell_techno_is_building ? DetonationSnap::CellCenter : DetonationSnap::TargetCoord};
	}

	return{};
}

}
