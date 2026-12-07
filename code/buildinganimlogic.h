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
}
