/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Tiberium path cost and the idle soldier stepping off a damaging cell.

#include "tibavoid.h"

#include <cstdio>
#include <set>
#include <utility>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


using TibAvoid::Soldier;

void Cost_Tests()
{
	Check(TibAvoid::Cost_Multiplier(true, true, true, 3.0f) == 3.0f, "a hurt soldier pays the setting on a Tiberium cell");
	Check(TibAvoid::Cost_Multiplier(true, true, false, 3.0f) == 1.0f, "a clear cell costs the usual");
	Check(TibAvoid::Cost_Multiplier(true, false, true, 3.0f) == 1.0f, "an immune soldier pays the usual");
	Check(TibAvoid::Cost_Multiplier(false, true, true, 3.0f) == 1.0f, "the rule off costs the usual");
	Check(TibAvoid::Cost_Multiplier(true, true, true, 0.2f) == 1.0f, "the cost never falls below one");
	Check(TibAvoid::Cost_Multiplier(true, true, true, 500.0f) == TibAvoid::MAX_COST, "the cost is capped");
}


void Due_Tests()
{
	int due = 0;
	for (int frame = 0; frame < 160; frame++) {
		if (TibAvoid::Is_Due(frame, 7)) due++;
	}
	Check(due == 10, "a soldier is looked at once per period");
	Check(TibAvoid::Is_Due(0, 0) && !TibAvoid::Is_Due(1, 0), "the check lands on a fixed frame");
	Check(TibAvoid::Is_Due(-16, 0), "a negative frame stays in range");
}


void Step_Off_Tests()
{
	Soldier s;
	Check(TibAvoid::Should_Step_Off(s), "an idle hurt soldier on Tiberium steps off");

	Soldier t = s;
	t.On_Tiberium = false;
	Check(!TibAvoid::Should_Step_Off(t), "off Tiberium it stays");
	t = s;
	t.Hurt = false;
	Check(!TibAvoid::Should_Step_Off(t), "an immune soldier stays");
	t = s;
	t.Active = false;
	Check(!TibAvoid::Should_Step_Off(t), "the rule off, it stays");
	t = s;
	t.Has_Destination = true;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier still carrying out a move stays on its order");
	t = s;
	t.Has_Target = true;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier in combat stays");
	t = s;
	t.In_Radio_Contact = true;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier loading or garrisoning stays");
	t = s;
	t.Holds_Ground = true;
	Check(!TibAvoid::Should_Step_Off(t), "Hold Ground stays");
	t = s;
	t.Order_Needs_Cell = true;
	Check(!TibAvoid::Should_Step_Off(t), "a capture or C4 order stays");
	t = s;
	t.In_Team = true;
	Check(!TibAvoid::Should_Step_Off(t), "a team member stays");
	t = s;
	t.Tethered = true;
	Check(!TibAvoid::Should_Step_Off(t), "a tethered soldier stays");
	t = s;
	t.Uninterruptible = true;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier in an unbreakable animation stays");
	t = s;
	t.Held_Prone = true;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier held prone stays");
	t = s;
	t.Idle_Mission = false;
	Check(!TibAvoid::Should_Step_Off(t), "a soldier on another mission stays");
}


void Spot_Tests()
{
	std::set<std::pair<int, int>> tiberium;
	std::set<std::pair<int, int>> blocked;
	auto free_cell = [&](int x, int y) { return(blocked.count({x, y}) == 0); };
	auto is_tib = [&](int x, int y) { return(tiberium.count({x, y}) != 0); };

	// A field five wide round the soldier at (10,10); the ring just outside is clear.
	for (int y = 8; y <= 12; y++) {
		for (int x = 8; x <= 12; x++) {
			tiberium.insert({x, y});
		}
	}
	TibAvoid::Spot spot = TibAvoid::Find_Step_Off(10, 10, free_cell, is_tib);
	Check(spot.Found && (spot.X - 10) * (spot.X - 10) + (spot.Y - 10) * (spot.Y - 10) == 9, "from the middle of a field it takes the nearest clear cell");

	spot = TibAvoid::Find_Step_Off(12, 10, free_cell, is_tib);
	Check(spot.Found && spot.X == 13 && spot.Y == 10, "at the edge it takes the closest clear cell");

	TibAvoid::Spot again = TibAvoid::Find_Step_Off(12, 10, free_cell, is_tib);
	Check(again.X == spot.X && again.Y == spot.Y, "the search is repeatable");

	spot = TibAvoid::Find_Step_Off(10, 10, free_cell, is_tib, 1);
	Check(!spot.Found, "a narrowed search looks only at the adjacent cells");
	spot = TibAvoid::Find_Step_Off(12, 10, free_cell, is_tib, 1);
	Check(spot.Found && spot.X == 13 && spot.Y == 10, "a narrowed search takes an adjacent clear cell");

	blocked.insert({13, 10});
	spot = TibAvoid::Find_Step_Off(12, 10, free_cell, is_tib);
	Check(spot.Found && !(spot.X == 13 && spot.Y == 10) && spot.X - 12 <= 1 && spot.Y - 10 <= 1, "an occupied cell is skipped");

	for (int y = 0; y < 20; y++) {
		for (int x = 0; x < 20; x++) {
			tiberium.insert({x, y});
		}
	}
	spot = TibAvoid::Find_Step_Off(10, 10, free_cell, is_tib);
	Check(!spot.Found, "a field wider than the radius gives no step-off");

	tiberium.clear();
	blocked.clear();
	spot = TibAvoid::Find_Step_Off(5, 5, free_cell, is_tib);
	Check(spot.Found && !(spot.X == 5 && spot.Y == 5), "the own cell is never chosen");
}

}


int main()
{
	Cost_Tests();
	Due_Tests();
	Step_Off_Tests();
	Spot_Tests();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
