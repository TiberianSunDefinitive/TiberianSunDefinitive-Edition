/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdlib>

/*
 * The arithmetic of the Tacitus Fragments mode (tacitus.cpp), free of engine types so that
 * tests/tacitus runs it alone: how many fragments a match has, the tech level ladder, the raid
 * time and who is decoding. Integers only, so every machine of a network game agrees.
 */
namespace TacitusMath
{
	constexpr int MAX_FRAGMENTS = 7;
	constexpr int MAX_STEPS = MAX_FRAGMENTS + 1;

	// Tech level for each count of stored fragments, from none stored to all stored.
	struct LadderType
	{
		int Count;				// Steps; one more than the fragments it is for.
		int Level[MAX_STEPS];
	};

	/// Five fragments for up to four players, seven for five or more.
	inline int Fragment_Count(int players)
	{
		return(players <= 4 ? 5 : 7);
	}

	/// The ladder the paper recommends for a fragment count (5 or 7).
	inline LadderType Default_Ladder(int fragments)
	{
		if (fragments >= 7) {
			return(LadderType{8, {1, 3, 4, 5, 7, 8, 9, 10}});
		}
		return(LadderType{6, {1, 3, 5, 7, 9, 10}});
	}

	/// Reads a comma separated ladder for the fragment count. The text must give exactly
	/// fragments + 1 levels from 1 to 10 that never fall; otherwise the default is returned.
	inline LadderType Parse_Ladder(char const * text, int fragments)
	{
		LadderType const fallback = Default_Ladder(fragments);
		if (text == nullptr || *text == '\0') {
			return(fallback);
		}
		LadderType ladder{};
		char const * at = text;
		while (*at != '\0') {
			char * end = nullptr;
			long const value = std::strtol(at, &end, 10);
			if (end == at || ladder.Count >= MAX_STEPS || value < 1 || value > 10) {
				return(fallback);
			}
			if (ladder.Count > 0 && value < ladder.Level[ladder.Count - 1]) {
				return(fallback);
			}
			ladder.Level[ladder.Count++] = (int)value;
			at = end;
			while (*at == ' ' || *at == '\t' || *at == ',') at++;
		}
		return(ladder.Count == fallback.Count ? ladder : fallback);
	}

	/// The tech level of a team that stores this many fragments.
	inline int Level_For(LadderType const & ladder, int stored)
	{
		if (ladder.Count <= 0) {
			return(1);
		}
		return(ladder.Level[std::clamp(stored, 0, ladder.Count - 1)]);
	}

	/// Frames a raider stands next to a store before it leaves with a fragment: half for a team
	/// that stores fewer fragments than the leading team. At least one frame.
	inline int Raid_Frames(int seconds, int ticks_per_second, int raider_stored, int leader_stored)
	{
		int frames = std::max(1, seconds * ticks_per_second);
		if (raider_stored < leader_stored) {
			frames = std::max(1, frames / 2);
		}
		return(frames);
	}

	/// The team (index into stored[]) that holds every fragment, or -1.
	inline int Decoding_Team(int const * stored, int teams, int fragments)
	{
		for (int team = 0; team < teams; team++) {
			if (fragments > 0 && stored[team] >= fragments) {
				return(team);
			}
		}
		return(-1);
	}

	/// A carrier's speed: the unit's speed times percent / 100 (percent held to 10-100).
	inline int Carrier_Speed(int speed, int percent)
	{
		return((int)((long long)speed * std::clamp(percent, 10, 100) / 100));
	}
}
