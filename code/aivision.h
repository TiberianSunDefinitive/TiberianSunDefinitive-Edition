/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"

class TechnoClass;
class FootClass;
class HouseClass;
class Cell;

/// <summary>
/// Shroud logic for computer controlled houses.
/// An AI house no longer knows where enemy objects are just because they exist. It knows
/// an enemy object when one of its own (or an ally's) objects has it within sight, when
/// the enemy attacked it, or when a structure was seen before. Units are remembered for a
/// while after they leave sight. Buildings are remembered for the rest of the match.
/// Stealthed objects are never seen unless a sensor, detector or ally covers them.
/// A hunter with nothing known to attack scouts the least recently seen ground instead.
/// The state is derived from the simulation (same on every client) and is not saved. After a
/// load the AI simply sees again within a fraction of a second.
/// </summary>
namespace AIVision
{
	/// Number of houses tracked. A house past this count is never restricted.
	constexpr int HOUSE_SLOTS = 16;

	/// Frames a unit stays known after it was last seen.
	constexpr int UNIT_MEMORY_FRAMES = 450;

	/// Is the restriction in force at all? False while the scenario loads and in debug maps.
	bool Active(void);

	/// Is this house subject to the restriction? Human controlled houses are not.
	bool Governs(HouseClass const * house);

	/// Updates what the house sees. Called from the house AI every frame, throttled inside.
	void Update(HouseClass * house);

	/// Does `by` know about `object` right now? Always true for a house that is not governed.
	bool Is_Known(TechnoClass const * object, HouseClass const * by);

	/// The attacker is revealed to the house that was hit.
	void Note_Attacker(TechnoClass const * attacker, HouseClass const * victim);

	/// Picks ground for an idle hunter to scout. False if there is nothing worth going to.
	bool Pick_Scout_Cell(FootClass const * scout, Cell & result);

	/// Clears the sector memory (new scenario).
	void Reset(void);
}
