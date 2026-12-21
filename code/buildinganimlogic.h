/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "banim.hh"

/*
 * Low-power ambient animation slot classification and hold predicate for buildings.
 * Kept engine-free so tests/lowpoweranim can exercise the exact rules directly.
 */
namespace BuildingAnimLogic
{
	inline bool Is_Ambient_Anim_Slot(int slot)
	{
		switch (slot) {
			case BANIM_UPGRADE_ONE:
			case BANIM_UPGRADE_TWO:
			case BANIM_UPGRADE_THREE:
			case BANIM_ACTIVE_ONE:
			case BANIM_ACTIVE_TWO:
			case BANIM_ACTIVE_THREE:
			case BANIM_ACTIVE_FOUR:
				return(true);
			default:
				return(false);
		}
	}

	inline bool Ambient_Anims_Held(
		bool disabled_anims_hold,
		bool powered_anims_held,
		bool has_upgrade_in_slot,
		bool upgrade_powered_on,
		bool lights_dark,
		int slot)
	{
		if (!disabled_anims_hold) {
			return(false);
		}
		if (powered_anims_held) {
			return(true);
		}
		if (has_upgrade_in_slot && !upgrade_powered_on) {
			return(true);
		}
		if (Is_Ambient_Anim_Slot(slot) && lights_dark) {
			return(true);
		}
		return(false);
	}

	inline bool Lights_Dark(
		bool is_on,
		int stun_duration,
		int strength,
		bool is_powered,
		int light_intensity,
		int drain,
		int purchase_price,
		int power,
		bool is_neutral_or_passive_house,
		bool has_powered_or_draining_upgrade,
		bool is_insignificant,
		bool is_nominal,
		int level,
		bool has_house,
		double power_fraction)
	{
		if (!is_on || stun_duration > 0 || strength == 0) {
			return(true);
		}
		if (is_neutral_or_passive_house) {
			return(false);
		}
		bool const passive_civilian_or_tech = drain == 0 && !is_powered && !has_powered_or_draining_upgrade
			&& (is_insignificant || is_nominal || level < 0);
		if (passive_civilian_or_tech) {
			return(false);
		}
		bool const map_post = is_powered && light_intensity > 0 && drain == 0 && purchase_price == 0;
		bool const needs_power = power <= 0 && !map_post;
		return(needs_power && has_house && power_fraction < 1.0);
	}

	inline bool Has_Silo_Launch_Anim(bool is_nuke_silo, char const * special_anim, char const * special_anim_damaged)
	{
		if (!is_nuke_silo) {
			return(false);
		}
		return((special_anim != nullptr && special_anim[0] != '\0')
			|| (special_anim_damaged != nullptr && special_anim_damaged[0] != '\0'));
	}

	inline bool Has_Anim_Spec(char const * normal, char const * damaged)
	{
		return((normal != nullptr && normal[0] != '\0')
			|| (damaged != nullptr && damaged[0] != '\0'));
	}

	inline bool Silo_Launch_Displaces_Active_One(bool is_nuke_silo, bool special_one_running)
	{
		return(is_nuke_silo && special_one_running);
	}

	inline bool Silo_Launch_Displaces_Active_One(
		bool is_nuke_silo,
		bool special_one_running,
		bool special_two_running,
		bool special_three_running)
	{
		return(is_nuke_silo && (special_one_running || special_two_running || special_three_running));
	}

	enum class SiloAnimAction : unsigned char {
		None = 0,
		StartSpecialTwo = 1,
		StartSpecialThree = 2,
		RestoreActiveOne = 3,
	};

	inline SiloAnimAction Silo_Next_Anim_On_Detach(
		int detached_slot,
		bool is_nuke_silo,
		bool constructing_or_selling,
		int strength,
		bool active_one_running,
		bool has_special_two,
		bool has_special_three)
	{
		if (!is_nuke_silo || constructing_or_selling || strength <= 0) {
			return(SiloAnimAction::None);
		}
		if (detached_slot == BANIM_SPECIAL_ONE) {
			if (has_special_two) {
				return(SiloAnimAction::StartSpecialTwo);
			}
			if (has_special_three) {
				return(SiloAnimAction::StartSpecialThree);
			}
			return(!active_one_running ? SiloAnimAction::RestoreActiveOne : SiloAnimAction::None);
		}
		if (detached_slot == BANIM_SPECIAL_TWO) {
			if (has_special_three) {
				return(SiloAnimAction::StartSpecialThree);
			}
			return(!active_one_running ? SiloAnimAction::RestoreActiveOne : SiloAnimAction::None);
		}
		if (detached_slot == BANIM_SPECIAL_THREE) {
			return(!active_one_running ? SiloAnimAction::RestoreActiveOne : SiloAnimAction::None);
		}
		return(SiloAnimAction::None);
	}

	inline bool Silo_Launch_Restores_Active_One(
		int detached_slot,
		bool is_nuke_silo,
		bool constructing_or_selling,
		int strength,
		bool active_one_running)
	{
		return(detached_slot == BANIM_SPECIAL_ONE
			&& is_nuke_silo
			&& !constructing_or_selling
			&& strength > 0
			&& !active_one_running);
	}

	inline bool Has_Firestorm_Hood_Anim(bool is_firestorm_gen, char const * special_anim)
	{
		return(is_firestorm_gen && special_anim != nullptr && special_anim[0] != '\0');
	}

	inline bool Firestorm_Hood_Displaces_Active_Two(
		bool has_firestorm_hood,
		bool firestorm_active,
		bool special_one_running)
	{
		return(has_firestorm_hood && (!firestorm_active || special_one_running));
	}

	inline bool Firestorm_Hood_Starts_Active_Two(
		int detached_slot,
		bool has_firestorm_hood,
		bool firestorm_active,
		bool constructing_or_selling,
		int strength,
		bool active_two_running)
	{
		return(detached_slot == BANIM_SPECIAL_ONE
			&& has_firestorm_hood
			&& firestorm_active
			&& !constructing_or_selling
			&& strength > 0
			&& !active_two_running);
	}
}
