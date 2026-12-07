/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/// Names derived from LightBehaviorNames
enum LightBehaviorType {
	LIGHT_BEHAVIOR_NONE,
	LIGHT_BEHAVIOR_SWEEP,
	LIGHT_BEHAVIOR_CIRCLE,
	LIGHT_BEHAVIOR_FOLLOW,
	LIGHT_BEHAVIOR_HOLD,		// The beam stays where it points (a player's Light Tower set to hold; spotlight.h).
	LIGHT_BEHAVIOR_SWEEP_NORTH,	// Sweeps across the arc facing screen north (up).
	LIGHT_BEHAVIOR_SWEEP_EAST,	// Sweeps across the arc facing screen east (right).
	LIGHT_BEHAVIOR_SWEEP_SOUTH,	// Sweeps across the arc facing screen south (down).
	LIGHT_BEHAVIOR_SWEEP_WEST,	// Sweeps across the arc facing screen west (left).

	LIGHT_BEHAVIOR_COUNT,
	LIGHT_BEHAVIOR_FIRST=0
};
