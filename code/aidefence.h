/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "diff.hh"

// Rules behind the computer's retaliation, base defence and trigger credit (ai_review.md items 11, 12
// and 16). They have no engine dependencies so a test can run them without game assets.
namespace AIDefence
{
	constexpr int CELL_LEPTONS = 256;

	// Cells a computer team member chases a shooter beyond the longer of its weapon range and sight.
	constexpr int RETALIATE_MARGIN_CELLS = 2;

	// Cells a defender may be from an attacked harvester or other unit outside the base.
	constexpr int RESCUE_REACH_CELLS = 25;


	// Leptons within which a computer team member answers a shooter it cannot hit from where it is.
	inline int Retaliate_Reach(int weapon_range, int sight_cells)
	{
		int const sight = sight_cells * CELL_LEPTONS;
		return((weapon_range > sight ? weapon_range : sight) + RETALIATE_MARGIN_CELLS * CELL_LEPTONS);
	}


	// Does the reach above bind this unit? Only a member of a team the computer made for itself, and
	// only while it has a target or a destination, so a unit standing idle under fire always answers.
	inline bool Retaliation_Leashed(bool in_team, bool autocreated, bool busy)
	{
		return(in_team && autocreated && busy);
	}


	// Defenders sent to a unit outside the base, out of those able to go: at most half, at least one.
	inline int Rescue_Limit(int able)
	{
		return(able <= 1 ? (able < 0 ? 0 : able) : (able + 1) / 2);
	}


	// The level gate of AITriggerTypeClass::Process. The campaign passes the scenario difficulty;
	// skirmish passes the house's handicap, whose order is the reverse of the trigger flags.
	inline bool Trigger_Level_Enabled(bool campaign, int level, bool easy, bool medium, bool hard)
	{
		if (level == DIFF_EASY) return(campaign ? easy : hard);
		if (level == DIFF_NORMAL) return(medium);
		if (level == DIFF_HARD) return(campaign ? hard : easy);
		return(true);
	}


	// The entry a roll in [0, sum of weights) lands on; weights below 1 count as 1.
	inline int Weighted_Index(int const * weights, int count, int roll)
	{
		for (int index = 0; index < count; index++) {
			int const weight = weights[index] < 1 ? 1 : weights[index];
			if (roll < weight) return(index);
			roll -= weight;
		}
		return(count - 1);
	}
}
