/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Disc Arena score table, end-of-time decision and dropship top-up.

#include "discarena.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}	// namespace


int main(void)
{
	using namespace DiscArena;

	// Top-up.
	Check(Topup(0, 12, 8) == 8, "an empty house gets the first squad in full");
	Check(Topup(8, 12, 4) == 4, "a later drop brings its squad while under the cap");
	Check(Topup(10, 12, 4) == 2, "a drop stops at the cap");
	Check(Topup(12, 12, 4) == 0 && Topup(15, 12, 4) == 0, "a house at or over the cap gets nothing");
	Check(Topup(-3, 12, 4) == 4, "a negative count is read as none");

	// Score table: houses 0 and 2 are one team (key 0), 1 alone, 3 not counted.
	std::vector<int> const teams = {0, 1, 0, -1};
	std::vector<int> const scores = {3, 5, 4, 9};
	std::vector<TeamScoreType> table = Team_Table(teams, scores);
	Check(table.size() == 2, "one row per counted team");
	Check(table[0].Team == 0 && table[0].Score == 7, "a team's houses add up, leader first");
	Check(table[1].Team == 1 && table[1].Score == 5, "the other team follows");
	Check(Leader(table) == 0, "a strict leader is found");

	std::vector<TeamScoreType> const level = Team_Table({0, 1, 2}, {2, 2, 1});
	Check(level[0].Team == 0 && level[1].Team == 1, "equal scores keep house order");
	Check(Leader(level) == -1, "a shared top score has no leader");
	Check(Leader({}) == -1, "an empty table has no leader");

	// Decision.
	int winner = 99;
	Check(Decide(false, table, winner) == VERDICT_PLAYING && winner == -1, "nothing is decided before time is up");
	Check(Decide(true, table, winner) == VERDICT_WIN && winner == 0, "the leader wins when time is up");
	Check(Decide(true, level, winner) == VERDICT_SUDDEN_DEATH && winner == -1, "a tie at the top goes to sudden death");
	std::vector<TeamScoreType> const broken = Team_Table({0, 1, 2}, {2, 3, 1});
	Check(Decide(true, broken, winner) == VERDICT_WIN && winner == 1, "the next point that breaks the tie wins");
	std::vector<TeamScoreType> const third = Team_Table({0, 1, 2}, {2, 2, 2});
	Check(Decide(true, third, winner) == VERDICT_SUDDEN_DEATH, "a trailing team catching up keeps sudden death going");

	std::printf("%s\n", Failures == 0 ? "All Disc Arena tests passed." : "Disc Arena tests FAILED.");
	return(Failures == 0 ? 0 : 1);
}
