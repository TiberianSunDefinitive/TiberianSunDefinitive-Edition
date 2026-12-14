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

	// What a never-seen enemy start position takes off a scouting score. It exceeds any distance term
	// on the largest map, so those starts come first. The original took off 600, worth 75 cells, and a
	// start farther than that lost to every unseen patch around the scout's own base.
	constexpr int SCOUT_START_FIRST = 1 << 20;

	// The score AIVision::Pick_Scout_Cell gives a patch of ground; the lowest is visited first.
	inline int Scout_Score(int distance_cells, bool seen, bool enemy_start, int jitter, bool fixed)
	{
		int score = distance_cells * 8 + (seen ? 400 : 0) + jitter;
		if (!seen && enemy_start) {
			score -= fixed ? SCOUT_START_FIRST : 600;
		}
		return(score);
	}

	// Does an earlier scout claim keep AIVision::Pick_Scout_Cell off a patch of ground? A claim lasts 900
	// frames for the whole house, so with the fix on it no longer hides an enemy start that is still unseen:
	// a team whose leader stopped on the way would otherwise turn back toward home until its own claim ran out.
	inline bool Scout_Claim_Blocks(bool claimed_recently, bool seen, bool enemy_start, bool fixed)
	{
		if (!claimed_recently) {
			return(false);
		}
		return(!(fixed && !seen && enemy_start));
	}

	// Numbered start positions a map can declare (MAX_START_POSITIONS, waypoints 0 to 7).
	constexpr int START_POSITIONS = 8;

	// Does a scout treat every possible start as an enemy start, rather than the start each enemy really took?
	// Only in a skirmish or network match whose players stand on numbered starts: a campaign map uses waypoints
	// 0 to 7 for its own scripts, Sole Survivor places nobody on them, and in Horde Defence co-op every player is
	// allied and the horde has no start. Horde Defence Versus keeps the lobby's teams on numbered starts, so it
	// looks at every possible start like any other match.
	inline bool Scout_All_Starts(bool fixed, bool campaign, bool sole_survivor, bool horde, bool horde_versus)
	{
		return(fixed && !campaign && !sole_survivor && (!horde || horde_versus));
	}

	// The starts a scout of a house looks at first, as a bit per waypoint 0 to 7: every start the map declares
	// (what the map preview shows a human) except the house's own and its allies'. It does not ask which start
	// an enemy took. own is -1 for a house that holds no numbered start.
	inline unsigned Possible_Start_Mask(unsigned declared, int own, unsigned allied)
	{
		unsigned mask = declared & ~allied & ((1u << START_POSITIONS) - 1u);
		if (own >= 0 && own < START_POSITIONS) {
			mask &= ~(1u << own);
		}
		return(mask);
	}
}
