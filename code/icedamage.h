/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ice destruction rules for explosions (#376).

#pragma once

namespace IceDamage {

inline int Sanitize_Ice_Strength(int value)
{
	return(value > 0 ? value : 0);
}

inline bool Can_Explosion_Attempt_Crack(bool ice_destruction_enabled, bool near_ground, bool warhead_wall_or_fire, bool on_high_bridge)
{
	return(ice_destruction_enabled && near_ground && warhead_wall_or_fire && !on_high_bridge);
}

inline bool Needs_Strength_Roll(int ice_strength)
{
	return(ice_strength > 0);
}

inline bool Roll_Cracks_Ice(int ice_strength, int strength, int roll)
{
	return(ice_strength <= 0 || roll < strength);
}

}
