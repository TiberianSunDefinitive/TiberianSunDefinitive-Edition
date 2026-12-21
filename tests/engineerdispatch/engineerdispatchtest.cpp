/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "engineerdispatch.h"

#include <cstdio>

namespace
{

using namespace EngineerDispatch;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


BuildingFacts Make_Enemy_Building(int x, int y, int cost = 1000, int strength = 800, int max_strength = 800)
{
	BuildingFacts f;
	f.Valid = true;
	f.Visible = true;
	f.Capturable = true;
	f.Strength = strength;
	f.MaxStrength = max_strength;
	f.Cost = cost;
	f.X = x;
	f.Y = y;
	f.Zone = 1;
	return(f);
}


BuildingFacts Make_Damaged_Ally_Building(int x, int y, int strength, int max_strength = 800)
{
	BuildingFacts f;
	f.Valid = true;
	f.Visible = true;
	f.Allied = true;
	f.Repairable = true;
	f.Strength = strength;
	f.MaxStrength = max_strength;
	f.X = x;
	f.Y = y;
	f.Zone = 1;
	return(f);
}


void Test_Quota_Calculation()
{
	using namespace EngineerDispatch;

	Check(Engineers_Needed_For_Capture(false, false, 1000, 1000, 0.25f, 1.0f / 3.0f) == 1,
		"standard instant-capture rule requires exactly one engineer at full health");

	Check(Engineers_Needed_For_Capture(true, false, 1000, 1000, 0.25f, 1.0f / 3.0f) == 4,
		"multi-engineer rule at full health requires three wear-down hits plus one capture");

	Check(Engineers_Needed_For_Capture(true, false, 500, 1000, 0.25f, 1.0f / 3.0f) == 2,
		"multi-engineer rule at half health requires one wear-down hit plus one capture");

	Check(Engineers_Needed_For_Capture(true, false, 200, 1000, 0.25f, 1.0f / 3.0f) == 1,
		"multi-engineer rule already in red health requires one engineer to capture");

	Check(Engineers_Needed_For_Capture(true, true, 1000, 1000, 0.25f, 1.0f / 3.0f) == 1,
		"indestructible capturable structure never queues pre-capture damage engineers");
}


void Test_Cluster_Fan_Out()
{
	using namespace EngineerDispatch;

	EngineerSample engineers[3] = {
		{10, 10, 1, false},
		{15, 10, 1, false},
		{11, 10, 1, false},
	};

	BuildingFacts b0 = Make_Enemy_Building(10, 12, 2000);
	BuildingFacts b1 = Make_Enemy_Building(13, 12, 1500);
	BuildingFacts b2 = Make_Enemy_Building(16, 12, 500);

	TargetSlot clicked = Evaluate_Target(b0, 100, true);
	TargetSlot siblings[2] = {
		Evaluate_Target(b1, 101, false),
		Evaluate_Target(b2, 102, false),
	};

	std::vector<Assignment> plan = Plan_Assignments(engineers, 3, clicked, siblings, 2);
	Check(plan.size() == 3, "three engineers fan out across three clustered enemy buildings");
	Check(plan[0].BuildingIndex == 100 && plan[0].EngineerIndex == 0,
		"clicked structure gets the nearest selected engineer first");
	Check(plan[1].BuildingIndex == 101 && plan[1].EngineerIndex == 2,
		"nearest sibling structure gets the next closest engineer");
	Check(plan[2].BuildingIndex == 102 && plan[2].EngineerIndex == 1,
		"third structure gets the engineer standing beside it");
}


void Test_Surplus_Withhold_And_Backup_Peel()
{
	using namespace EngineerDispatch;

	EngineerSample engineers[3] = {
		{20, 20, 1, false},
		{10, 11, 1, false},
		{14, 15, 1, false},
	};

	BuildingFacts lone = Make_Enemy_Building(10, 10, 2000);
	TargetSlot clicked = Evaluate_Target(lone, 55, true);

	std::vector<Assignment> first_click = Plan_Assignments(engineers, 3, clicked, nullptr, 0);
	Check(first_click.size() == 1 && first_click[0].EngineerIndex == 1 && first_click[0].BuildingIndex == 55,
		"lone target claims only the one nearest engineer and withholds the two surplus engineers");

	// Intentional second click while engineer 1 is already committed peels off one backup engineer.
	engineers[1].AlreadyOnClicked = true;
	std::vector<Assignment> second_click = Plan_Assignments(engineers, 3, clicked, nullptr, 0);
	Check(second_click.size() == 1 && second_click[0].EngineerIndex == 2 && second_click[0].BuildingIndex == 55,
		"repeat click on a lone target peels off one backup engineer while keeping the third in reserve");
}


void Test_Damaged_Base_Triage_And_Inbound_Skip()
{
	using namespace EngineerDispatch;

	EngineerSample engineers[2] = {
		{30, 30, 1, false},
		{31, 30, 1, false},
	};

	BuildingFacts clicked_b = Make_Damaged_Ally_Building(30, 32, 600, 800);
	BuildingFacts scratched_b = Make_Damaged_Ally_Building(32, 32, 700, 800);
	BuildingFacts critical_b = Make_Damaged_Ally_Building(34, 32, 120, 800);
	BuildingFacts already_covered_b = Make_Damaged_Ally_Building(31, 32, 100, 800);
	already_covered_b.InboundEngineers = 1;

	TargetSlot clicked = Evaluate_Target(clicked_b, 10, true);
	TargetSlot siblings[3] = {
		Evaluate_Target(scratched_b, 11, false),
		Evaluate_Target(critical_b, 12, false),
		Evaluate_Target(already_covered_b, 13, false),
	};

	Check(siblings[2].Needed == 0, "sibling building with an engineer already inbound needs zero more");

	std::vector<Assignment> plan = Plan_Assignments(engineers, 2, clicked, siblings, 3);
	Check(plan.size() == 2 && plan[0].BuildingIndex == 10 && plan[1].BuildingIndex == 12,
		"second engineer repairs the most badly damaged uncovered friendly building in the cluster");
}


void Test_Category_And_Shroud_Isolation()
{
	using namespace EngineerDispatch;

	BuildingFacts neutral_spike = Make_Enemy_Building(40, 40, 500);
	neutral_spike.PassiveOwner = true;
	neutral_spike.TechBuilding = true;
	TargetSlot clicked = Evaluate_Target(neutral_spike, 1, true);

	BuildingFacts adjacent_enemy_turret = Make_Enemy_Building(42, 40, 800);
	TargetSlot turret_slot = Evaluate_Target(adjacent_enemy_turret, 2, false);
	Check(!Sibling_Matches_Clicked(clicked, neutral_spike, turret_slot, adjacent_enemy_turret),
		"clicking a neutral tech structure does not fan surplus engineers into enemy base buildings");

	BuildingFacts shrouded_neutral = neutral_spike;
	shrouded_neutral.X = 43;
	shrouded_neutral.Visible = false;
	TargetSlot shrouded_slot = Evaluate_Target(shrouded_neutral, 3, false);
	Check(shrouded_slot.Kind == TASK_NONE && !Sibling_Matches_Clicked(clicked, neutral_spike, shrouded_slot, shrouded_neutral),
		"shrouded structures are never auto-targeted by surplus engineers");

	BuildingFacts enemy_factory = Make_Enemy_Building(50, 50, 2000);
	TargetSlot clicked_enemy = Evaluate_Target(enemy_factory, 4, true);
	BuildingFacts insignificant_prop = Make_Enemy_Building(52, 50, 50);
	insignificant_prop.Insignificant = true;
	TargetSlot prop_slot = Evaluate_Target(insignificant_prop, 5, false);
	Check(!Sibling_Matches_Clicked(clicked_enemy, enemy_factory, prop_slot, insignificant_prop),
		"insignificant props are ignored when fanning out across an enemy base");
}

}


int main()
{
	Test_Quota_Calculation();
	Test_Cluster_Fan_Out();
	Test_Surplus_Withhold_And_Backup_Peel();
	Test_Damaged_Base_Triage_And_Inbound_Skip();
	Test_Category_And_Shroud_Isolation();
	if (Failures > 0) {
		std::printf("%d checks failed\n", Failures);
		return(1);
	}
	std::printf("All EngineerDispatch checks passed.\n");
	return(0);
}
