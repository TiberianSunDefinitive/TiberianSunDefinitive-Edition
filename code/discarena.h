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
#include <vector>

/*
 * The arithmetic of the Disc Arena mode (gamemode.cpp), free of engine types so that
 * tests/discarena runs it alone: the team score table, the end-of-time decision and the
 * dropship top-up. Every function depends only on its arguments.
 */
namespace DiscArena
{
	/// Soldiers a drop brings: the squad size, cut so the house does not pass the cap.
	inline int Topup(int alive, int cap, int squad)
	{
		return(std::max(0, std::min(squad, cap - std::max(0, alive))));
	}

	struct TeamScoreType
	{
		int Team;		// The team's key: the first house of the team in house order.
		int Score;
	};

	/// Adds up the houses' scores per team. team_of[i] is the team key of house i, or -1 for a
	/// house that is not counted. Teams come leader first; equal scores keep house order.
	inline std::vector<TeamScoreType> Team_Table(std::vector<int> const & team_of, std::vector<int> const & score)
	{
		std::vector<TeamScoreType> table;
		for (size_t house = 0; house < team_of.size() && house < score.size(); house++) {
			if (team_of[house] < 0) continue;
			auto found = std::find_if(table.begin(), table.end(), [&](TeamScoreType const & row) { return(row.Team == team_of[house]); });
			if (found == table.end()) {
				table.push_back({team_of[house], score[house]});
			} else {
				found->Score += score[house];
			}
		}
		std::stable_sort(table.begin(), table.end(), [](TeamScoreType const & a, TeamScoreType const & b) {
			return(a.Score > b.Score);
		});
		return(table);
	}

	/// The team ahead of every other, or -1 when two or more share the top score or there is none.
	inline int Leader(std::vector<TeamScoreType> const & table)
	{
		if (table.empty()) return(-1);
		if (table.size() > 1 && table[1].Score == table[0].Score) return(-1);
		return(table[0].Team);
	}

	enum VerdictType
	{
		VERDICT_PLAYING,		// Time is not up.
		VERDICT_WIN,			// winner holds the team that won.
		VERDICT_SUDDEN_DEATH	// Time is up with the top score shared: the next point that breaks the tie wins.
	};

	inline VerdictType Decide(bool time_up, std::vector<TeamScoreType> const & table, int & winner)
	{
		winner = -1;
		if (!time_up) return(VERDICT_PLAYING);
		winner = Leader(table);
		return(winner >= 0 ? VERDICT_WIN : VERDICT_SUDDEN_DEATH);
	}
}
