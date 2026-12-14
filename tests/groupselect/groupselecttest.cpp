/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Harvesters in a drag box (groupselect.h).

#include "groupselect.h"

#include <cstdio>
#include <vector>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	Check(GroupSelect::Skips_Harvester(true, true, true), "a harvester is left out of a box that holds another unit");
	Check(!GroupSelect::Skips_Harvester(true, true, false), "a box of harvesters alone selects them");
	Check(!GroupSelect::Skips_Harvester(true, false, true), "other units are never skipped");
	Check(!GroupSelect::Skips_Harvester(false, true, true), "with the option off a harvester is selected");
	using GroupSelect::Kind;
	auto const kind = [](Kind k) { return(k); };
	std::vector<Kind> const other_first = {Kind::OTHER_UNIT, Kind::HARVESTER, Kind::HARVESTER};
	std::vector<Kind> const harvester_first = {Kind::HARVESTER, Kind::NOT_SELECTABLE, Kind::OTHER_UNIT};
	std::vector<Kind> const harvesters_only = {Kind::HARVESTER, Kind::NOT_SELECTABLE, Kind::HARVESTER};
	// 71314f3a stopped looking at the first other unit, so a box drawn other-unit-first kept its harvesters.
	Check(GroupSelect::Sweep_Has_Other_Unit(other_first, kind), "a unit drawn before the harvesters still counts");
	Check(GroupSelect::Sweep_Has_Other_Unit(harvester_first, kind), "a unit drawn after the harvesters counts");
	Check(!GroupSelect::Sweep_Has_Other_Unit(harvesters_only, kind), "harvesters and unselectable objects alone are no other unit");
	Check(!GroupSelect::Sweep_Has_Other_Unit(std::vector<Kind>{}, kind), "an empty box holds no other unit");
	return(Failures == 0 ? 0 : 1);
}
