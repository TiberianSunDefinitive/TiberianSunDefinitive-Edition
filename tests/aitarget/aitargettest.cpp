/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the computer player's target and enemy rules with no engine and no game data: with the
// switch off each gives the original answer, with it on a full-map threat scan still tells near
// from far, an ally or an empty house is never picked as the enemy, and an attack step scouts only
// for a bounded time.

#include <cstdio>

#include "aitarget.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


// The score Evaluate_Object keeps from Target_Threat: the stock default distance coefficient is -10,
// the other terms together stay within about 1,100 points, and anything below 1 is raised to 1.
int Score(int other_terms, int leptons, int range_cells, bool fixed)
{
	int const distance = AITarget::Threat_Distance(leptons, fixed);
	int const beyond = distance - range_cells > 0 ? distance - range_cells : 0;
	int const value = (int)(other_terms + beyond * -10.0 + 100000.0);
	return(value < 1 ? 1 : value);
}


void Test_Distance()
{
	int const cell = AITarget::LEPTONS_PER_CELL;

	Check(AITarget::Threat_Distance(40 * cell, false) == 40 * cell, "switch off: the firing-position distance stays in leptons");
	Check(AITarget::Threat_Distance(40 * cell, true) == 40, "switch on: the firing-position distance is in cells");
	Check(AITarget::Threat_Distance(cell - 1, true) == 0, "switch on: less than a cell away counts as 0");

	Check(Score(500, 45 * cell, 5, false) == 1 && Score(0, 80 * cell, 5, false) == 1, "switch off: every target 45 cells out scores the floor");
	Check(Score(0, 45 * cell, 5, true) > Score(0, 80 * cell, 5, true), "switch on: a nearer target still scores higher");
	Check(Score(400, 60 * cell, 5, true) > Score(0, 30 * cell, 5, true), "switch on: the enemy-house bonus outweighs 30 extra cells");
	Check(Score(0, 3 * cell, 5, true) == Score(0, 5 * cell, 5, true), "switch on: within weapon range distance costs nothing");
}


void Test_Enemy()
{
	Check(AITarget::Enemy_Candidate(false, false, false, true, false, 10, false), "switch off: an ally may be picked, as the original did");
	Check(!AITarget::Enemy_Candidate(false, false, false, true, false, 10, true), "switch on: an ally is never picked");
	Check(!AITarget::Enemy_Candidate(false, false, false, false, false, 0, true), "switch on: a house with nothing left is not picked");
	Check(!AITarget::Enemy_Candidate(false, false, false, false, true, 3, true), "switch on: an observer is not picked");
	Check(AITarget::Enemy_Candidate(false, false, false, false, false, 1, true), "switch on: a rival with one object is picked");

	bool never = true;
	for (int fixed = 0; fixed < 2; fixed++) {
		never = never && !AITarget::Enemy_Candidate(true, false, false, false, false, 5, fixed != 0);
		never = never && !AITarget::Enemy_Candidate(false, true, false, false, false, 5, fixed != 0);
		never = never && !AITarget::Enemy_Candidate(false, false, true, false, false, 5, fixed != 0);
	}
	Check(never, "itself, a passive house and a defeated house are never picked");
}


void Test_Scouting()
{
	Check(!AITarget::Keeps_Scouting(false, false, 1000, true), "switch off: an attack step with no target ends at once");
	Check(AITarget::Keeps_Scouting(true, false, 1000, true), "switch on: with no target known the team scouts");
	Check(!AITarget::Keeps_Scouting(true, true, 1000, true), "switch on: a team with a target attacks it");
	Check(!AITarget::Keeps_Scouting(true, false, 0, true), "switch on: scouting ends when its time runs out");
	Check(!AITarget::Keeps_Scouting(true, false, 1000, false), "switch on: a team with nothing to fire does not scout");
	Check(AITarget::TEAM_SCOUT_FRAMES > 0 && AITarget::TEAM_SCOUT_FRAMES <= 15 * 60 * 5, "the scouting time is set and at most five game minutes");
}

}


int main()
{
	Test_Distance();
	Test_Enemy();
	Test_Scouting();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
