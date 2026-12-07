/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure decision helper for jumpjet Assign_Destination while WalkLocomotion is still moving.
namespace JumpjetQueue
{
	enum WalkAssignAction {
		WALK_ASSIGN_DIRECT = 0,
		WALK_ASSIGN_CLEAR_ENTER,
		WALK_ASSIGN_PREPEND_HEAD,
	};


	inline WalkAssignAction On_Walk_Assign(
		bool has_target,
		bool type_is_jumpjet,
		bool loco_is_moving,
		bool loco_is_walk,
		bool is_mission_enter,
		bool has_archive_target)
	{
		if (!has_target || !type_is_jumpjet || !loco_is_moving || !loco_is_walk) {
			return(WALK_ASSIGN_DIRECT);
		}
		if (is_mission_enter) {
			return(WALK_ASSIGN_CLEAR_ENTER);
		}
		if (!has_archive_target) {
			return(WALK_ASSIGN_PREPEND_HEAD);
		}
		return(WALK_ASSIGN_DIRECT);
	}
}
