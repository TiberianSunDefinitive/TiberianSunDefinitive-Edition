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

class Cell;
class FootClass;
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
///   - A veinhole whose veins harm a "new" skirmish computer (destroyed or hurt its units or
///     structures, reached its base or the ground its harvesters work) is answered: three to six
///     idle direct-fire vehicles, most damage first, are sent to destroy it (with fewer idle, the
///     attack teams still gathering at home make up the three; failing that the threat waits), never while the base is under attack; a try that failed is followed by
///     another after a wait while the veins stay at the base or kill (aiveinthreat.h, AIVein*).
/// The houses' playing styles (aipersonality.h) set how much cliffs matter. Only what the
/// house has seen counts (aivision.h); the terrain itself is public knowledge.
/// Nothing here is saved: after a load the timers and records start over.
/// </summary>
namespace AIOpportunity
{
	/// Called from the house AI every frame. Does real work only on the house's own slow ticks.
	void Update(HouseClass * house);

	/// Called from a computer soldier's guard and hunt missions. True if the soldier used an
	/// ability (took cover in a structure, went to capture one) and so has new orders.
	bool Infantry_Ability(InfantryClass * soldier);

	/// The veins at the cell did damage to an object of the house (destroyed: it died of it).
	/// Called from AnimClass::Vein_Attack_AI, the one place veins deal damage.
	void Vein_Harm(HouseClass * house, Cell const & cell, int damage, bool destroyed);

	/// Is the vehicle, in no team, attacking a veinhole for a house that answers them (a "new" skirmish computer)? No team,
	/// escort or scout job takes it then. Nothing is stored: it ends with the hole, or when the vehicle gets another target.
	bool On_Vein_Errand(FootClass const * foot);

	/// Forgets every house's records (new scenario or a load).
	void Reset(void);
}
