/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Tiberium lifeforms (visceroids, floaters, fiends) and the human players they attack. Alliances are one way: a
// campaign map lists Neutral among the player's allies without Neutral listing the player, so Neutral's lifeforms hunt
// the player's units while those units count them as friends, and in skirmish Neutral sits out as a passive house.
// The decisions are kept free of game state so they can be tested.
namespace LifeformThreat
{
	// Is a lifeform hostile to a viewing house? An armed one is when its own house does not count the viewer as an ally.
	constexpr bool Is_Hostile(bool lifeform, bool armed, bool owner_allies_viewer)
	{
		return(lifeform && armed && !owner_allies_viewer);
	}


	// Does the viewer treat the object as a friend? A hostile lifeform never is, whatever the viewer's own alliances say.
	constexpr bool Counts_As_Ally(bool viewer_allies_owner, bool hostile_lifeform)
	{
		return(viewer_allies_owner && !hostile_lifeform);
	}


	// Is the object left out of a target scan because its house is passive in a multiplayer game? A hostile lifeform is not.
	constexpr bool Passive_Owner_Skipped(bool passive_owner, bool campaign, bool hostile_lifeform)
	{
		return(passive_owner && !campaign && !hostile_lifeform);
	}


	// Does a player's unforced click or a unit's pathing treat the object as neutral rather than an enemy to attack?
	constexpr bool Counts_As_Neutral(bool viewer_allies_owner, bool passive_owner, bool campaign, bool hostile_lifeform)
	{
		return(Counts_As_Ally(viewer_allies_owner, hostile_lifeform) || Passive_Owner_Skipped(passive_owner, campaign, hostile_lifeform));
	}
}
