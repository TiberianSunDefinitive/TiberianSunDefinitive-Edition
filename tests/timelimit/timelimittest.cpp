/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The match time limit: the lobby's choices, the warning marks and the decision at time up.

#include "discarena.h"
#include "timelimit.h"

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

	// Lobby choices.
	Check(TimeLimit::Next(0, 1) == 5 && TimeLimit::Next(20, 1) == 30, "the next choice up");
	Check(TimeLimit::Next(60, 1) == 0, "past the last choice wraps to off");
	Check(TimeLimit::Next(0, -1) == 60, "below off wraps to the last choice");
	Check(TimeLimit::Next(30, -1) == 20, "the next choice down");
	Check(TimeLimit::Next(25, 1) == 30 && TimeLimit::Next(25, -1) == 20, "a mode's own value moves to the nearest choice");
	Check(TimeLimit::Label(0) == "Off" && TimeLimit::Label(20) == "20 min", "labels");

	// Warning marks: limit 20 minutes, ending at 1 200 000 ms.
	long long const limit = 20 * 60000LL;
	long long const end = limit;
	Check(TimeLimit::Crossed(end - 60001, end - 59990, end, limit, 60000), "the one minute mark is crossed");
	Check(!TimeLimit::Crossed(end - 60000, end - 59990, end, limit, 60000), "a mark already passed is not crossed again");
	Check(TimeLimit::Crossed(end - 10005, end - 10000, end, limit, 10000), "the ten second mark is crossed on the dot");
	Check(!TimeLimit::Crossed(0, 20, 60000, 60000, 60000), "a one minute limit does not warn at the start");

	// Teams: houses 0 and 2 together (key 0), house 1 alone, house 3 together with 1 (key 1).
	std::vector<TeamScoreType> table = Team_Table({0, 1, 0, 1, -1}, {1500, 900, 400, 700, 99999});
	Check(table.size() == 2 && table[0].Team == 0 && table[0].Score == 1900 && table[1].Score == 1600, "team scores add up, leader first");

	int winner = 99;
	Check(Decide(false, table, winner) == VERDICT_PLAYING && winner == -1, "nothing is decided before time is up");
	Check(Decide(true, table, winner) == VERDICT_WIN && winner == 0, "at time up the team ahead wins");

	// A tie between the leaders goes to sudden death until one team is strictly ahead.
	std::vector<TeamScoreType> const tied = Team_Table({0, 1, 2}, {800, 800, 300});
	Check(Decide(true, tied, winner) == VERDICT_SUDDEN_DEATH && winner == -1, "a tie at the top goes to sudden death");
	std::vector<TeamScoreType> const still = Team_Table({0, 1, 2}, {900, 900, 900});
	Check(Decide(true, still, winner) == VERDICT_SUDDEN_DEATH, "a third team drawing level keeps sudden death going");
	std::vector<TeamScoreType> const ahead = Team_Table({0, 1, 2}, {900, 950, 900});
	Check(Decide(true, ahead, winner) == VERDICT_WIN && winner == 1, "the first team strictly ahead wins sudden death");

	std::printf("%s\n", Failures == 0 ? "All time limit tests passed." : "Time limit tests FAILED.");
	return(Failures == 0 ? 0 : 1);
}
