/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure cloaking rules for CloakStop consistency and adjacent enemy sensor blocking.
namespace CloakRules
{
	inline bool Foot_Allowed_To_Recloak(bool base_allowed, bool cloak_stop, bool loco_is_moving)
	{
		return(base_allowed && (!cloak_stop || !loco_is_moving));
	}


	inline bool Techno_Should_Uncloak(
		bool is_allowed_to_recloak,
		bool is_immobilized,
		bool has_ability_cloak,
		bool cell_cloaked)
	{
		if (!is_allowed_to_recloak || is_immobilized) {
			if (has_ability_cloak) {
				return(false);
			}
			if (!cell_cloaked) {
				return(true);
			}
		}
		return(false);
	}


	inline bool Adjacent_Sensor_Blocks_Recloak(
		bool has_techno,
		bool has_house,
		bool allied,
		bool is_scanner,
		bool has_ability_sensors)
	{
		return(has_techno && has_house && !allied && (is_scanner || has_ability_sensors));
	}
}
