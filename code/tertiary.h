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


	// With TertiaryWhileMoving=yes the weapon is a contact weapon on the nose: it reaches only what the hull
	// touches or nearly touches, and works while the vehicle drives, while its main weapon streams, and while
	// a burrower levels out at the surface.

	// May it work now? The locomotor allows fire on the surface; a burrower's allows none in its dig cycle, of
	// which a contact weapon gets the last phase, on the ground. A cloaked vehicle stays hidden and idle.
	constexpr bool Contact_Ready(bool locomotor_allows_fire, bool emerging, bool cloaked)
	{
		return((locomotor_allows_fire || emerging) && !cloaked);
	}


	// The reach of a weapon range between centres, less the third of a cell the engine's range test takes off.
	constexpr int Contact_Reach(int range)
	{
		return(range - 256 / 3);
	}


	// The most a touched target may stand above or below, in leptons: one and a half height levels, so a
	// slope is crossed and a ledge is not.
	constexpr int Contact_Height = 156;

	// Is a point at this offset from the vehicle's centre within a contact weapon's reach? A structure is
	// measured to each cell of its footprint, so its size neither adds reach nor takes it away.
	constexpr bool Within_Contact(int dx, int dy, int dz, int reach)
	{
		if (reach <= 0 || dz > Contact_Height || dz < -Contact_Height) {
			return(false);
		}
		return((long long)dx * dx + (long long)dy * dy + (long long)dz * dz <= (long long)reach * reach);
	}


	// The strength of one bite at a wall. A wall loses a level by a chance of damage over its own strength, made for
	// single heavy shells; at that rate a stream of light bites takes longer over sandbags than over a tank.
	constexpr int Wall_Bite_Scale = 8;

	constexpr int Wall_Bite(int damage)
	{
		return(damage * Wall_Bite_Scale);
	}


	// May the weapon work on this overlay? Only on a wall of a kind TertiaryChewsWalls= names, whose owner is an
	// enemy that is not a bystander house and with whom no truce holds.
	constexpr bool Chews_Wall(bool is_wall, bool named, bool has_owner, bool ally, bool bystander, bool truce)
	{
		return(is_wall && named && has_owner && !ally && !bystander && !truce);
	}


	// Is a structure a part of a wall? A contact weapon leaves those alone: it neither picks them nor hurts them
	// when it works beside them. A gate is an ordinary structure.
	constexpr bool Wall_Part(bool laser_fence, bool laser_fence_post, bool firestorm_wall)
	{
		return(laser_fence || laser_fence_post || firestorm_wall);
	}


	// Does a contact weapon leave what it is working on for what a new scan found? A wall is a stopgap. The
	// vehicle's own order target comes first, and a structure gives way to a vehicle or soldier that comes up to
	// the nose; two targets of the same kind never swap, so the damage is not split between them.
	constexpr bool Contact_Switches(bool held_wall, bool held_structure, bool held_ordered, bool found_ordered, bool found_mobile)
	{
		if (held_wall) {
			return(true);
		}
		return(!held_ordered && (found_ordered || (held_structure && found_mobile)));
	}


	// A scan keeps the first of equal candidates, which are met nearest first.
	constexpr bool Better_Candidate(int value, int best_value)
	{
		return(value > best_value);
	}


	// How far a bearing lies off the facing, 0 (dead ahead) to 128 (behind). Facings are 0..255 around the circle.
	constexpr int Bearing_Off(int facing, int bearing)
	{
		int const diff = ((bearing - facing) & 255);
		return(diff > 128 ? 256 - diff : diff);
	}


	// Is a target at this bearing inside the arc (degrees, centred on the body facing)? Facings are 0..255
	// around the circle. An arc of 360 or more, or an omni-fire weapon, covers every bearing.
	constexpr bool In_Arc(int facing, int bearing, int arc_degrees, bool omni_fire)
	{
		if (omni_fire || arc_degrees >= 360) {
			return(true);
		}
		return(Bearing_Off(facing, bearing) * 720 <= arc_degrees * 256);
	}
}
