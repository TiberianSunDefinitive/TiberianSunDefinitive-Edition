/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the computer-player economy rules with no engine and no game data: the Tiberium-short
// recheck fires once per period per house on staggered frames, extra refineries stay near the
// first one, the placement fallback ring visits each cell once, and a forming team launches
// part-filled only when it is old, has members and cannot fill.

#include <cstdio>
#include <set>
#include <utility>

#include "aieconomy.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


void Test_Tiberium_Recheck()
{
	using namespace AIEconomy;
	for (int house = 0; house < 8; house++) {
		int hits = 0;
		for (long frame = 0; frame < TIBERIUM_RECHECK_PERIOD; frame++) {
			hits += Tiberium_Short_Recheck_Due(frame, house) ? 1 : 0;
		}
		if (hits != 1) {
			Check(false, "each house rechecks once per period");
			return;
		}
	}
	Check(true, "each house rechecks once per period");
	Check(Tiberium_Short_Recheck_Due(0, 0), "house 0 rechecks on frame 0");
	Check(!Tiberium_Short_Recheck_Due(0, 1), "house 1 does not recheck on frame 0");
	Check(Tiberium_Short_Recheck_Due(TIBERIUM_RECHECK_PERIOD - TIBERIUM_RECHECK_STAGGER, 1), "house 1 rechecks 37 frames before the period ends");
	Check(!Tiberium_Short_Recheck_Due(-1, 0), "a negative frame never rechecks");
}


void Test_Refinery_Slots()
{
	using namespace AIEconomy;
	Check(Extra_Refinery_Last_Slot(3, 20) == 6, "an extra refinery follows at most the fourth slot after the first");
	Check(Extra_Refinery_Last_Slot(3, 5) == 4, "the range stops at the end of the plan");
	Check(Extra_Refinery_Last_Slot(3, 4) == 3, "a refinery at the end of the plan is followed directly");
	Check(Extra_Refinery_Last_Slot(3, 2) == 3, "the range never starts before the first refinery");
}


void Test_Ring()
{
	using namespace AIEconomy;
	bool ok = true;
	for (int radius = 1; radius <= PLACEMENT_FALLBACK_RADIUS && ok; radius++) {
		std::set<std::pair<int, int>> seen;
		for (int index = 0; index < Ring_Cell_Count(radius); index++) {
			int dx = 0;
			int dy = 0;
			Ring_Cell(radius, index, dx, dy);
			int const chebyshev = std::max(dx < 0 ? -dx : dx, dy < 0 ? -dy : dy);
			if (chebyshev != radius || !seen.insert(std::make_pair(dx, dy)).second) {
				ok = false;
				break;
			}
		}
	}
	Check(ok, "each ring cell lies on its ring and is visited once");
	int dx = 1;
	int dy = 1;
	Ring_Cell(0, 0, dx, dy);
	Check(dx == 0 && dy == 0 && Ring_Cell_Count(0) == 1, "radius 0 is the centre cell");
	Ring_Cell(2, 0, dx, dy);
	Check(dx == -2 && dy == -2, "a ring starts at its top left corner");
}


void Test_Team_Launch()
{
	using namespace AIEconomy;
	Check(Launch_Unfilled_Team(9001, 9000, true, false), "an old team that cannot fill launches");
	Check(!Launch_Unfilled_Team(9000, 9000, true, false), "a team no older than the delay waits");
	Check(!Launch_Unfilled_Team(9001, 9000, true, true), "a team that can still fill waits");
	Check(!Launch_Unfilled_Team(9001, 9000, false, false), "an empty team never launches");
}


void Test_Team_Group()
{
	using namespace AIEconomy;
	Check(Team_Group(-40094, true, -1, true) == -40094, "the campaign keeps Group when SkirmishGroup is given");
	Check(Team_Group(-40094, true, -1, false) == -1, "skirmish takes SkirmishGroup");
	Check(Team_Group(-40094, false, -1, false) == -40094, "skirmish keeps Group without SkirmishGroup");
	Check(Team_Group(-1, false, 7, true) == -1, "the campaign keeps Group without SkirmishGroup");
}


void Test_Raise_Money()
{
	using namespace AIEconomy;
	Check(Raise_Money_Applies(false, false), "a computer short of money raises it in other modes");
	Check(!Raise_Money_Applies(true, false), "no money raising without refineries");
	Check(!Raise_Money_Applies(false, true), "no money raising in Orbital Drop");
	Check(!Raise_Money_Applies(true, true), "no money raising in Orbital Drop without refineries");
}

}


int main()
{
	Test_Tiberium_Recheck();
	Test_Refinery_Slots();
	Test_Ring();
	Test_Team_Launch();
	Test_Team_Group();
	Test_Raise_Money();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
