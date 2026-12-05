/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// HoverInPlace=yes on an aircraft type: a move order that ends over open ground leaves the aircraft hovering at
// its flight level on guard, instead of landing there or flying home. It goes home as before once its ammunition
// is spent. Under the Definitive rules any aircraft sent onto water hovers there on guard the same way for
// WATER_TICKS game ticks (armed or not), then flies home. Pure logic, so the rule is tested on its own
// (tests/hoverhold).

namespace HoverHold
{
	struct State
	{
		bool Key;			// the type has HoverInPlace=yes
		bool Armed;			// it carries a weapon
		int Ammo;			// rounds left; -1 means the type has no ammunition limit
		bool Loaner;		// a reinforcement or support craft that leaves the map when done
		bool InTeam;		// an AI team steers it
		bool Docking;		// it is going to (or in radio contact with) a pad, repair bay or other building
		bool InAir;			// it is airborne
		int WaterTicks;		// ticks left of hovering over water it was sent onto (0 = none)
	};

	// How long an aircraft sent onto water hovers there before it flies home (12 seconds).
	constexpr int WATER_TICKS = 180;

	// Does the aircraft hold its height where it stands instead of landing or heading home?
	constexpr bool Holds(State const & state)
	{
		bool const water = state.WaterTicks > 0;
		if (!state.Key && !water) {
			return(false);
		}
		bool const can_stay = state.Armed ? state.Ammo != 0 : water;
		return(can_stay && !state.Loaner && !state.InTeam && !state.Docking && state.InAir);
	}

	// Ticks left after one more tick: the count runs down only while the aircraft is up and not on its way to the
	// water, and a landing ends it.
	constexpr int Water_Tick(int ticks, bool travelling, bool in_air)
	{
		if (ticks <= 0) {
			return(0);
		}
		if (travelling) {
			return(ticks);
		}
		return(in_air ? ticks - 1 : 0);
	}
}
