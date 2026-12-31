/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace WallTarget {

inline bool Owner_Index_Valid(int owner, int house_count)
{
	return(owner >= 0 && owner < house_count);
}

inline constexpr bool Can_House_Bit_Test(int house_id)
{
	return(house_id >= 0 && house_id < 32);
}

inline constexpr bool Can_Evaluate_Wall_Weapon(
	bool has_weapon,
	bool has_warhead,
	bool is_wall_destroyer,
	bool has_bullet,
	bool is_anti_ground)
{
	return(has_weapon && has_warhead && is_wall_destroyer && (!has_bullet || is_anti_ground));
}

inline bool Can_Destroy_Wall(bool has_warhead, bool is_wall_destroyer, bool is_wood_destroyer, bool is_wood_armor)
{
	return(has_warhead && (is_wall_destroyer || (is_wood_destroyer && is_wood_armor)));
}

inline bool Target_On_Ground(bool target_on_ground, bool target_is_cell)
{
	return(target_on_ground || target_is_cell);
}

inline bool Can_Fire_At_Layer(
	bool has_weapon,
	bool has_bullet,
	bool is_anti_air,
	bool is_anti_ground,
	bool target_in_air,
	bool target_on_ground)
{
	if (!has_weapon || !has_bullet) {
		return(false);
	}
	if (target_in_air && !is_anti_air) {
		return(false);
	}
	if (target_on_ground && !is_anti_ground) {
		return(false);
	}
	return(true);
}

inline bool Weapon_May_Hit_Layer(
	bool has_weapon,
	bool is_spawner,
	bool has_bullet,
	bool is_anti_air,
	bool is_anti_ground,
	bool target_in_air,
	bool target_on_ground,
	bool target_is_cell)
{
	if (!has_weapon) {
		return(false);
	}
	if (is_spawner && !has_bullet) {
		return(true);
	}
	return(Can_Fire_At_Layer(
		true,
		has_bullet,
		is_anti_air,
		is_anti_ground,
		target_in_air,
		Target_On_Ground(target_on_ground, target_is_cell)));
}

inline bool May_Never_Hit_Slots(
	bool is_hunter_seeker,
	bool slot0_equipped,
	bool slot0_hits,
	bool slot1_equipped,
	bool slot1_hits,
	bool check_tertiary,
	bool slot2_equipped,
	bool slot2_hits)
{
	if (is_hunter_seeker) {
		return(false);
	}
	bool armed = false;
	if (slot0_equipped) {
		if (slot0_hits) {
			return(false);
		}
		armed = true;
	}
	if (slot1_equipped) {
		if (slot1_hits) {
			return(false);
		}
		armed = true;
	}
	if (check_tertiary && slot2_equipped) {
		if (slot2_hits) {
			return(false);
		}
		armed = true;
	}
	return(armed);
}

inline bool Can_Target_Wall_Cell(
	bool ctrl_down,
	bool has_overlay,
	bool is_vein,
	bool is_hostile_owner,
	bool overlay_is_wall,
	bool has_warhead,
	bool is_wall_destroyer,
	bool is_wood_destroyer,
	bool is_wood_armor)
{
	return(ctrl_down || !has_overlay || is_vein
		|| (is_hostile_owner && overlay_is_wall
			&& Can_Destroy_Wall(has_warhead, is_wall_destroyer, is_wood_destroyer, is_wood_armor)));
}

inline bool Can_Evaluate_Anti_Value(
	bool has_weapon,
	bool has_bullet,
	bool has_warhead,
	bool is_anti_ground,
	int rof)
{
	return(has_weapon && has_bullet && has_warhead && is_anti_ground && rof > 0);
}

}
