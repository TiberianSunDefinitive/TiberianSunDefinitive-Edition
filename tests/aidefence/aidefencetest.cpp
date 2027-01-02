/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the computer's retaliation reach, the share of defenders sent to a unit outside the base,
// the trigger level gate that decides which triggers learn from a team, and the weighted pick the
// Hunter-Seeker uses, with no engine and no game data.

#include <cstdio>

#include "aibase.h"
#include "aidefence.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


void Test_Retaliate_Reach()
{
	using namespace AIDefence;
	Check(Retaliate_Reach(5 * 256, 6) == 8 * 256, "sight longer than range: sight plus two cells");
	Check(Retaliate_Reach(10 * 256, 6) == 12 * 256, "range longer than sight: range plus two cells");
	Check(Retaliate_Reach(0, 0) == 2 * 256, "no range, no sight: the margin alone");

	Check(Retaliation_Leashed(true, true, true), "a busy member of an autocreated team is held to the reach");
	Check(!Retaliation_Leashed(true, true, false), "an idle member under fire always answers");
	Check(!Retaliation_Leashed(true, false, true), "a scripted team's member answers as the original did");
	Check(!Retaliation_Leashed(false, true, true), "a unit outside a team answers as the original did");
}


void Test_Rescue_Limit()
{
	using namespace AIDefence;
	Check(Rescue_Limit(0) == 0, "no one able, no one sent");
	Check(Rescue_Limit(1) == 1, "one able, one sent");
	Check(Rescue_Limit(2) == 1, "two able, one sent");
	Check(Rescue_Limit(5) == 3, "five able, three sent");
	Check(Rescue_Limit(6) == 3, "six able, three sent");
	Check(Rescue_Limit(-1) == 0, "a negative count sends no one");
}


void Test_Trigger_Level()
{
	using namespace AIDefence;
	// Campaign: the scenario difficulty reads the flags in order.
	Check(Trigger_Level_Enabled(true, DIFF_EASY, true, false, false), "campaign easy reads the easy flag");
	Check(!Trigger_Level_Enabled(true, DIFF_EASY, false, true, true), "campaign easy ignores medium and hard");
	Check(Trigger_Level_Enabled(true, DIFF_HARD, false, false, true), "campaign hard reads the hard flag");

	// Skirmish: handicap 0 is the hardest computer, so it reads the hard flag.
	Check(Trigger_Level_Enabled(false, DIFF_EASY, false, false, true), "handicap 0 (hard computer) reads the hard flag");
	Check(!Trigger_Level_Enabled(false, DIFF_EASY, true, true, false), "handicap 0 skips easy and medium triggers");
	Check(Trigger_Level_Enabled(false, DIFF_NORMAL, false, true, false), "handicap 1 reads the medium flag");
	Check(!Trigger_Level_Enabled(false, DIFF_NORMAL, true, false, true), "a hard-only trigger does not learn from a medium house");
	Check(Trigger_Level_Enabled(false, DIFF_HARD, true, false, false), "handicap 2 (easy computer) reads the easy flag");

	Check(Trigger_Level_Enabled(false, 7, false, false, false), "an out of range level is not gated");
}


void Test_Weighted_Index()
{
	using namespace AIDefence;
	int const weights[3] = {100, 300, 0};
	Check(Weighted_Index(weights, 3, 0) == 0, "roll 0 lands on the first entry");
	Check(Weighted_Index(weights, 3, 99) == 0, "last roll of the first weight stays on it");
	Check(Weighted_Index(weights, 3, 100) == 1, "next roll moves to the second entry");
	Check(Weighted_Index(weights, 3, 399) == 1, "second entry covers its whole weight");
	Check(Weighted_Index(weights, 3, 400) == 2, "a zero weight still counts as one");

	// Over every roll, each entry is chosen as often as its weight.
	int hits[3] = {0, 0, 0};
	for (int roll = 0; roll < 401; roll++) {
		hits[Weighted_Index(weights, 3, roll)]++;
	}
	Check(hits[0] == 100 && hits[1] == 300 && hits[2] == 1, "each entry is drawn in proportion to its weight");
}

void Test_Urban_Garrison_And_Passive_Guards()
{
	// Nearest_Defence recognizes garrisoned skyscrapers & JR stations as armed structures.
	Check(!AIBase::Building_Is_Armed(false, false), "unarmed empty civilian structure is not a defence anchor");
	Check(AIBase::Building_Is_Armed(true, false), "normal turret/tower is an armed defence anchor");
	Check(AIBase::Building_Is_Armed(false, true), "garrisoned firing skyscraper/station is an armed defence anchor");
	Check(AIBase::Building_Danger_Risk(0, 75, true) == 75 && AIBase::Building_Danger_Risk(0, 0, true) == 1,
		"garrisoned firing structure contributes non-zero danger risk");
	Check(AIBase::Building_Danger_Risk(0, 75, false) == 0,
		"empty or non-firing civilian structure contributes zero danger risk");
	Check(AIBase::Cover_Garrison_Has_Room(2) && !AIBase::Cover_Garrison_Has_Room(3),
		"selective cover garrisoning caps occupancy at Cargo < 3");

	// Take_Survey, Base_Attacked, Unit_Attacked, Harvester_Hit ignore IsMultiplayPassive Neutral units in skirmish.
	Check(AIBase::Passive_Owner_Ignored(true, false), "skirmish: Neutral passive traffic/TKARMD/TKRIOT ignored by base defence");
	Check(!AIBase::Passive_Owner_Ignored(false, false), "skirmish: active enemy house is never ignored");
	Check(!AIBase::Passive_Owner_Ignored(true, true), "campaign: passive/civilian house behavior stays bit-identical");
	Check(!AIBase::Passive_Owner_Ignored(false, true), "campaign: enemy house behavior stays bit-identical");
}

}


int main()
{
	Test_Retaliate_Reach();
	Test_Rescue_Limit();
	Test_Trigger_Level();
	Test_Weighted_Index();
	Test_Urban_Garrison_And_Passive_Guards();

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
