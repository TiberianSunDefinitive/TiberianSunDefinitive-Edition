/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Which units carry tail lamps (tactical.cpp, vehicle and infantry lights). Render only.
 *
 * Tail lamps belong to wheeled and tracked hulls. A unit that walks, hovers on jets, rides the Hover locomotor
 * (Hover MLRS, limpet drone) or floats has none, and neither has one drawn from sprites (walkers and creatures)
 * or marked NonVehicle= in the rules: the Cyborg Reaper walks on the Drive locomotor, so the locomotor alone does
 * not tell.
 */
namespace UnitLamps
{
	inline bool Has_Taillights(bool table_no_tail, bool infantry, bool legged_locomotor, bool sprite_art, bool non_vehicle, bool hover_locomotor = false)
	{
		return(!table_no_tail && !infantry && !legged_locomotor && !sprite_art && !non_vehicle && !hover_locomotor);
	}

	// Height above ground at which a rising digger breaks the surface: TunnelLocomotionClass::Process_Ascending throws its dig burst there.
	int const BREACH_HEIGHT = -50;

	/*
	 * Whether a unit's lamps (and its travel dust) belong on the surface this frame. A digger (Devil's Tongue,
	 * Subterranean APC) shows none while it sinks, travels underground or rises, until the frame it breaks the
	 * surface; height is its height above ground in leptons.
	 */
	inline bool On_Surface(bool digger, bool underground_layer, int height, bool surfacing)
	{
		if (underground_layer) {
			return(false);
		}
		if (!digger || height >= 0) {
			return(true);
		}
		return(surfacing && height > BREACH_HEIGHT);
	}
}
