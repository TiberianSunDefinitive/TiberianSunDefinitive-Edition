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
// from far, an ally or an empty house is never picked as the enemy, an attack step scouts only
// for a bounded time, and a scout visits unseen enemy start positions first.

#include <cstdio>

#include "aibase.h"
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


// Grand Canyon, seed 2110: a team at its base at waypoint 1 had unseen ground 6 cells away and the
// enemy start at waypoint 0 about 150 cells away.
void Test_Scout_Ground()
{
	int const near_unseen_off = AITarget::Scout_Score(6, false, false, 40, false);
	int const far_start_off = AITarget::Scout_Score(150, false, true, 0, false);
	Check(near_unseen_off < far_start_off, "switch off: unseen ground beside the base beats a start 150 cells away");

	int const near_unseen = AITarget::Scout_Score(6, false, false, 40, true);
	int const far_start = AITarget::Scout_Score(150, false, true, 0, true);
	int const map_corner_start = AITarget::Scout_Score(512, false, true, 40, true);
	Check(far_start < near_unseen, "switch on: an unseen enemy start 150 cells away comes first");
	Check(map_corner_start < AITarget::Scout_Score(0, false, false, 0, true), "switch on: a start across the largest map still comes first");
	Check(AITarget::Scout_Score(40, false, true, 0, true) < far_start, "switch on: of two unseen starts the nearer comes first");
	Check(AITarget::Scout_Score(150, true, true, 0, true) > near_unseen, "switch on: a start already seen gets no priority");
	Check(AITarget::Scout_Score(10, false, false, 0, true) == AITarget::Scout_Score(10, false, false, 0, false), "ground that is no start scores as before");
}

// Grand Canyon, seed 2110, fix-round review: a Hard Guerrilla team claimed the enemy start at frame 5301, its
// leader stopped at 5464, and the house-wide 900-frame claim sent it to ground 15 to 40 cells from home.
void Test_Scout_Claim()
{
	Check(AITarget::Scout_Claim_Blocks(true, false, true, false), "switch off: a claimed enemy start is skipped as before");
	Check(!AITarget::Scout_Claim_Blocks(true, false, true, true), "switch on: a claimed enemy start that is still unseen stays on offer");
	Check(AITarget::Scout_Claim_Blocks(true, true, true, true), "switch on: a claimed start that has been seen is skipped");
	Check(AITarget::Scout_Claim_Blocks(true, false, false, true), "switch on: claimed ground that is no start is skipped");
	Check(!AITarget::Scout_Claim_Blocks(false, false, false, true), "unclaimed ground is never blocked");
	Check(!AITarget::Scout_Claim_Blocks(false, true, true, false), "unclaimed ground is never blocked, switch off");
}

int Bits(unsigned mask)
{
	int count = 0;
	for (; mask != 0; mask &= mask - 1) {
		count++;
	}
	return(count);
}

// The scout looks first at every start the map declares, not at the one each enemy took.
void Test_Possible_Starts()
{
	unsigned const four = 0x0Fu;		// Grand Canyon: waypoints 0 to 3.
	Check(AITarget::Possible_Start_Mask(four, 1, 0) == 0x0Du, "four starts: the house's own start is left out");
	Check(AITarget::Possible_Start_Mask(four, 1, 1u << 3) == 0x05u, "four starts: an ally's start is left out too");
	Check(AITarget::Possible_Start_Mask(four, 1, (1u << 3) | (1u << 1)) == 0x05u, "an ally on the house's own start changes nothing more");
	Check(AITarget::Possible_Start_Mask(four, -1, 0) == four, "a house on open ground looks at every start");

	unsigned const two = 0x03u;		// Hot Springs: waypoints 0 and 1.
	Check(AITarget::Possible_Start_Mask(two, 0, 0) == 0x02u, "two starts: the house on 0 is left exactly start 1");
	Check(AITarget::Possible_Start_Mask(two, 1, 0) == 0x01u, "two starts: the house on 1 is left exactly start 0");
	Check(Bits(AITarget::Possible_Start_Mask(two, 1, 0)) == 1, "two starts leave exactly one");

	unsigned const eight = 0xFFu;		// Forest Fires: waypoints 0 to 7.
	Check(Bits(AITarget::Possible_Start_Mask(eight, 5, 0)) == 7, "eight starts, two players: seven are possible");
	Check(Bits(AITarget::Possible_Start_Mask(eight, 5, (1u << 2) | (1u << 6))) == 5, "eight starts, two allies: five are possible");
	Check(AITarget::Possible_Start_Mask(0x1FFu, 0, 0) == 0xFEu, "nothing past waypoint 7 counts as a start");
	Check(AITarget::Possible_Start_Mask(0x05u, 1, 0) == 0x05u, "an undeclared waypoint is never a start");

	// Every possible start comes before any other ground until it has been seen, whatever stands there.
	unsigned const mask = AITarget::Possible_Start_Mask(four, 1, 0);
	int const near_ground = AITarget::Scout_Score(0, false, false, 0, true);
	bool all_first = true;
	bool none_once_seen = true;
	for (int spot = 0; spot < AITarget::START_POSITIONS; spot++) {
		bool const start = ((mask >> spot) & 1u) != 0;
		int const unseen = AITarget::Scout_Score(512, false, start, 40, true);
		int const seen = AITarget::Scout_Score(10, true, start, 0, true);
		if (start && !(unseen < near_ground)) {
			all_first = false;
		}
		if (seen <= AITarget::Scout_Score(10, false, false, 40, true)) {
			none_once_seen = false;
		}
		if (!start && unseen < near_ground) {
			all_first = false;
		}
	}
	Check(all_first, "every possible start, and nothing else, comes first while unseen");
	Check(none_once_seen, "a possible start is dealt with once its ground has been seen");

	Check(AITarget::Scout_All_Starts(true, false, false, false, false), "skirmish and network matches look at every possible start");
	Check(!AITarget::Scout_All_Starts(false, false, false, false, false), "switch off: as before");
	Check(!AITarget::Scout_All_Starts(true, true, false, false, false), "campaign: as before");
	Check(!AITarget::Scout_All_Starts(true, false, true, false, false), "Sole Survivor: as before");
	Check(!AITarget::Scout_All_Starts(true, false, false, true, false), "Horde Defence co-op: as before");
	Check(AITarget::Scout_All_Starts(true, false, false, true, true), "Horde Defence Versus looks at every possible start");
	Check(!AITarget::Scout_All_Starts(false, false, false, true, true), "Horde Defence Versus, switch off: as before");
}

void Test_Urban_Garrison_Opportunity()
{
	// GHOST (Occupier=no, Assaulter=yes): never enters empty neutral buildings (entry 1), DOES breach enemy garrisons (entry 2).
	Check(AIBase::Garrison_Opportunity_Action(false, true, 1, true, false, false) == 0,
		"GHOST (Assaulter-only) never enters empty neutral building");
	Check(AIBase::Garrison_Opportunity_Action(false, true, 2, true, false, false) == 2,
		"GHOST (Assaulter-only) breaches nearby enemy-garrisoned building");

	// E2 (Occupier=yes, Assaulter=yes): breaches enemy garrisons (2) and enters safe cover buildings (1).
	Check(AIBase::Garrison_Opportunity_Action(true, true, 2, true, false, false) == 2,
		"E2 (Occupier+Assaulter) breaches enemy-garrisoned building");
	Check(AIBase::Garrison_Opportunity_Action(true, true, 1, true, false, false) == 1,
		"E2 takes cover in healthy, non-burning, non-rail-adjacent building");

	// E1/E3 (Occupier=yes, Assaulter=no): never breaches (0); skips burning, rail-adjacent, or yellow-damaged buildings.
	Check(AIBase::Garrison_Opportunity_Action(true, false, 2, true, false, false) == 0,
		"E1/E3 (Occupier-only) cannot breach enemy garrison");
	Check(AIBase::Garrison_Opportunity_Action(true, false, 1, true, false, false) == 1,
		"E1/E3 enters healthy safe neutral/friendly building");
	Check(AIBase::Garrison_Opportunity_Action(true, false, 1, true, true, false) == 0,
		"skips actively burning building for garrison cover");
	Check(AIBase::Garrison_Opportunity_Action(true, false, 1, true, false, true) == 0,
		"skips rail-adjacent building for garrison cover");
	Check(AIBase::Garrison_Opportunity_Action(true, false, 1, false, false, false) == 0,
		"skips damaged building below yellow health for garrison cover");
	Check(AIBase::Garrison_Opportunity_Action(true, true, 0, true, false, false) == 0,
		"refused entry_type 0 produces no action");

	// Passive-owner exclusion matches AITarget::Enemy_Candidate in skirmish while leaving campaign identical.
	Check(!AIBase::Active_Enemy_Owner(false, true, false) && AIBase::Active_Enemy_Owner(false, true, true),
		"passive owner excluded in skirmish, preserved in campaign");
}

}


int main()
{
	Test_Distance();
	Test_Enemy();
	Test_Scouting();
	Test_Scout_Ground();
	Test_Scout_Claim();
	Test_Possible_Starts();
	Test_Urban_Garrison_Opportunity();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
