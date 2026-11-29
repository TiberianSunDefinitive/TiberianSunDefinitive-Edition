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

class HouseClass;

class InfantryClass;

/// <summary>
/// What a computer house in skirmish or multiplayer makes of the map, apart from its normal
/// production and attack teams.
///   - Destroyable cliffs whose collapse opens a route to the enemy (the only route, or a
///     much shorter one through the corridor between the two bases) are a plan of the
///     house's: a couple of idle units are sent to bring one down. This runs on a slow
///     timer and is capped to one cliff at a time.
///   - Garrisons and tech structures are abilities of the soldiers, not plans of the house.
///     A soldier fighting right next to a structure it could occupy may take cover in it,
///     and an idle engineer that finds itself by a tech structure nobody holds captures it.
///     Nothing is sent across the map for either.
/// The houses' playing styles (aipersonality.h) set how much cliffs matter. Only what the
/// house has seen counts (aivision.h); the terrain itself is public knowledge.
/// Nothing here is saved: after a load the timers start over.
/// </summary>
namespace AIOpportunity
{
	/// Called from the house AI every frame. Does real work only on the house's own slow ticks.
	void Update(HouseClass * house);

	/// Called from a computer soldier's guard and hunt missions. True if the soldier used an
	/// ability (took cover in a structure, went to capture one) and so has new orders.
	bool Infantry_Ability(InfantryClass * soldier);
}
