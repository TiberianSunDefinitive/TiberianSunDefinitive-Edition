/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Who holds a garrisoned civilian structure, and what a soldier walking in may do there.

#pragma once

namespace GarrisonHold {

// Is the structure open to any occupier, as an empty neutral one is? A structure with soldiers
// inside is held by their house whatever that house is: the campaign gives some heroes and their
// squads to the Special house or to a civilian-side house.
inline bool Is_Unheld(bool neutral_owner, int occupants)
{
	return(neutral_owner && occupants == 0);
}


// How a soldier may enter: 0 not at all, 1 as an occupant, 2 by breaching an enemy garrison
// (which kills the soldiers inside).
inline int Entry_Type(bool unheld, bool allied_holder, int occupants, int capacity, bool occupier, bool assaulter)
{
	if (!unheld && !allied_holder) {
		return((occupants > 0 && assaulter) ? 2 : 0);
	}
	if (!occupier || occupants >= capacity) {
		return(0);
	}
	return(1);
}


// Does a soldier walking in take the structure over? Only an empty one, or one cleared by a breach;
// a friend joining soldiers already inside leaves the structure, and them, to their house.
inline bool Entry_Takes_Over(bool same_house, int occupants, bool allied_holder)
{
	return(!same_house && (occupants == 0 || !allied_holder));
}


// Is an occupant mission-critical, so that it leaves a falling, breached or burning structure alive
// instead of dying with it? In a campaign mission: a soldier on the player's side that a trigger
// watches die (Umagon's "Umagon dies"), or any soldier of a second house the mission hands the player
// (the mutants, Tratos, Oxanna).
inline bool Is_Critical(bool campaign, bool player_side, bool second_house, bool death_watched)
{
	return(campaign && player_side && (second_house || death_watched));
}

}
