/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "stance.h"

// The tertiary weapon of a vehicle (Tertiary=, TechnoTypeClass::Weapons[3]). The decisions are kept free of
// game state so they can be tested.
namespace TertiaryWeapon
{
	constexpr int Slot = 3;


	// A tertiary weapon is chosen over the primary or secondary when it hurts the target more than the
	// ready ones (best_weight is zero while they rearm), or when nothing else can hurt the target at all
	// (others_able false). One that cannot reach the target never draws the vehicle in after it while
	// another weapon could hurt the target. Weights come from Weight().
	constexpr bool Selected(int best_weight, int tertiary_weight, bool tertiary_in_range, bool others_able)
	{
		if (tertiary_weight <= 0) {
			return(false);
		}
		return(tertiary_in_range ? tertiary_weight > best_weight : !others_able);
	}


	// The weight the selection gives a weapon that is ready to fire on a target of some armour.
	constexpr int Weight(double warhead_modifier, bool in_range)
	{
		return(in_range ? static_cast<int>(warhead_modifier * 1000) * 2 : static_cast<int>(warhead_modifier * 1000));
	}


	// With TertiaryIndependent=yes the weapon is an automated turret: it scans for its own target and
	// fires on its own timer (TechnoClass::Tertiary_AI) while the unit does something else.

	// A scan runs when no target is held and the scan timer has run out; the delay differs a little
	// from unit to unit so the scans of a group do not land on one frame.
	constexpr int Scan_Interval = 8;

	constexpr int Scan_Delay(int id)
	{
		return(Scan_Interval + (id & 3));
	}

	constexpr bool Scan_Due(bool has_target, int scan_timer)
	{
		return(!has_target && scan_timer == 0);
	}


	// Hold Fire silences the turret like any other weapon that acts on its own; a disabled unit (stunned,
	// being deployed, inside a transport, dying) fires nothing.
	constexpr bool Operational(StanceType stance, bool disabled)
	{
		return(Stance::Acquires_Targets(stance) && !disabled);
	}


	// A held target is dropped when it is gone, has become an ally, is hidden by a cloak, has left the
	// weapon's range, or the projectile can no longer hit it.
	constexpr bool Keeps_Target(bool alive, bool ally, bool hidden, bool in_range, bool can_hit)
	{
		return(alive && !ally && !hidden && in_range && can_hit);
	}


	// A scan keeps the first of equal candidates, which are met nearest first.
	constexpr bool Better_Candidate(int value, int best_value)
	{
		return(value > best_value);
	}


	// Is a target at this bearing inside the arc (degrees, centred on the body facing)? Facings are 0..255
	// around the circle. An arc of 360 or more, or an omni-fire weapon, covers every bearing.
	constexpr bool In_Arc(int facing, int bearing, int arc_degrees, bool omni_fire)
	{
		if (omni_fire || arc_degrees >= 360) {
			return(true);
		}
		int diff = ((bearing - facing) & 255);
		if (diff > 128) {
			diff = 256 - diff;
		}
		return(diff * 720 <= arc_degrees * 256);
	}
}
