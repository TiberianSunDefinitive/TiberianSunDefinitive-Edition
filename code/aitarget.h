/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Rules behind the computer player's target and enemy choices (modernization/docs/ai_review.md items 3, 6
// and the scouting rule). No engine dependencies, so tests/aitarget runs them without game data. Each
// takes the AIFix switch as an argument and gives the original answer when it is off.
namespace AITarget
{
	// Leptons per cell; techno.cpp checks that it matches CELL_LEPTON.
	constexpr int LEPTONS_PER_CELL = 256;

	// Frames one attack step of a computer team spends scouting for a target before it gives up: five game minutes.
	constexpr int TEAM_SCOUT_FRAMES = 4500;

	// The distance Target_Threat charges for when it is given a firing position. The original measured
	// that one in leptons against a weapon range in cells, so every known object past about 39 cells
	// scored the same floor of 1.
	inline int Threat_Distance(int leptons, bool in_cells)
	{
		return(in_cells ? leptons / LEPTONS_PER_CELL : leptons);
	}

	// Can a house be picked as the nearest enemy? Add_Anger refuses an ally, so the original pick could
	// settle on one and leave the house with no enemy at all.
	inline bool Enemy_Candidate(bool self, bool passive, bool defeated, bool ally, bool observer, int objects, bool fixed)
	{
		if (self || passive || defeated) {
			return(false);
		}
		return(!fixed || (!ally && !observer && objects > 0));
	}

	// Does an attack step with nothing to attack go looking instead of ending? It keeps looking while its
	// scouting time lasts and it still has something to fire.
	inline bool Keeps_Scouting(bool scouts, bool has_target, int frames_left, bool armed)
	{
		return(scouts && !has_target && frames_left > 0 && armed);
	}
}
