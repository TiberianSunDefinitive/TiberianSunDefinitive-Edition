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

namespace UnitTransform {

constexpr bool Uses_Transform(bool has_deploys_into, bool has_transforms_into)
{
	return(!has_deploys_into && has_transforms_into);
}

constexpr bool Has_Enough_Charge(bool requires_full_charge, unsigned current_charge, unsigned max_charge)
{
	return(!requires_full_charge || current_charge >= max_charge);
}

constexpr bool Can_Transform_Now(
	bool has_deploys_into,
	bool has_transforms_into,
	bool requires_full_charge,
	unsigned current_charge,
	unsigned max_charge,
	bool is_immobilized,
	bool in_tube)
{
	return(Uses_Transform(has_deploys_into, has_transforms_into)
		&& !is_immobilized
		&& !in_tube
		&& Has_Enough_Charge(requires_full_charge, current_charge, max_charge));
}

enum class CursorResult {
	None,
	Deploy,
	NoDeploy
};

constexpr CursorResult Self_Action(
	bool has_deploys_into,
	bool has_transforms_into,
	bool requires_full_charge,
	unsigned current_charge,
	unsigned max_charge,
	bool is_immobilized)
{
	if (!Uses_Transform(has_deploys_into, has_transforms_into)) {
		return(CursorResult::None);
	}
	if (is_immobilized || !Has_Enough_Charge(requires_full_charge, current_charge, max_charge)) {
		return(CursorResult::NoDeploy);
	}
	return(CursorResult::Deploy);
}

constexpr int Transferred_Strength(double health_ratio, int new_max_strength)
{
	int const capped_max = std::max(1, new_max_strength);
	int const scaled = int(health_ratio * capped_max);
	return(std::clamp(scaled, 1, capped_max));
}

constexpr int Transferred_Ammo(int old_ammo, int new_max_ammo)
{
	if (new_max_ammo < 0) {
		return(-1);
	}
	return(std::clamp(old_ammo, 0, new_max_ammo));
}

constexpr int Effective_Build_Count(
	int base_count,
	bool has_deploys_into,
	int deployed_building_count,
	bool has_transforms_into,
	bool same_type,
	int transformed_unit_count)
{
	if (has_deploys_into) {
		return(base_count + deployed_building_count);
	}
	if (has_transforms_into && !same_type) {
		return(base_count + transformed_unit_count);
	}
	return(base_count);
}

constexpr bool Should_Carry_Target(
	bool target_exists,
	bool target_active,
	bool target_in_limbo,
	bool new_unit_armed,
	bool target_legal_for_new_unit)
{
	return(target_exists && target_active && !target_in_limbo && new_unit_armed && target_legal_for_new_unit);
}

}
