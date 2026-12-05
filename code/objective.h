/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cassert>	// tevent.hh uses assert without including it.

#include "tevent.hh"

class HouseClass;
class TechnoClass;

// Mission objectives as the map's triggers define them, so a unit on the aggressive stance can leave them
// alone (Definitive rules; a direct attack order still works). An object is an objective when a trigger
// on its own tag watches its loss (destroyed, attacked, damaged, spied, stolen, or a structure entered),
// or when an enabled trigger makes the unit's house lose once its house has lost units or structures (the
// civilians of a "protect the town" mission). No list per mission is kept.
namespace Objective
{
	// Does this event on an object's own tag watch what happens to that object?
	constexpr bool Event_Watches_Object(TEventType event, bool structure)
	{
		switch (event) {
			case TEVENT_DESTROYED:
			case TEVENT_DESTROYED_ANY:
			case TEVENT_DESTROYED_ANY_X:
			case TEVENT_ATTACKED:
			case TEVENT_ATTACKED_BY:
			case TEVENT_FIRST_DAMAGED:
			case TEVENT_FIRST_DAMAGED_ANY:
			case TEVENT_ENTER_YELLOW:
			case TEVENT_ENTER_YELLOW_ANY:
			case TEVENT_ENTER_RED:
			case TEVENT_ENTER_RED_ANY:
			case TEVENT_SPIED:
			case TEVENT_THIEVED:
			case TEVENT_EVAC_CIVILIAN:
				return(true);
			case TEVENT_PLAYER_ENTERED:
				return(structure);
			default:
				return(false);
		}
	}


	// Does this event count a house's losses? The house is the event's own for the "all destroyed" kinds
	// and the trigger's house for the "number destroyed" kinds.
	constexpr bool Event_Counts_Losses(TEventType event)
	{
		return(event == TEVENT_UNITS_DESTROYED || event == TEVENT_BUILDINGS_DESTROYED || event == TEVENT_ALL_DESTROYED ||
			event == TEVENT_NUNITS_DESTROYED || event == TEVENT_NBUILDINGS_DESTROYED);
	}


	constexpr bool Event_Names_House(TEventType event)
	{
		return(event == TEVENT_UNITS_DESTROYED || event == TEVENT_BUILDINGS_DESTROYED || event == TEVENT_ALL_DESTROYED);
	}


	// Is this object one the map's triggers watch, for a unit of the viewing house? Reads only synced
	// trigger and tag state.
	bool Is_Objective(TechnoClass const * object, HouseClass const * viewer);

	// Drops the per-frame cache of protected houses (scenario start and load).
	void Clear(void);
}
