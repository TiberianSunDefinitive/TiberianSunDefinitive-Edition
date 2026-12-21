/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "prereqgroups.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Built-in group lookup (case-insensitive).
	Check(PrereqGroups::Find_Builtin_Group("POWER") == -1, "POWER maps to -1");
	Check(PrereqGroups::Find_Builtin_Group("factory") == -2, "factory maps to -2");
	Check(PrereqGroups::Find_Builtin_Group("Barracks") == -3, "Barracks maps to -3");
	Check(PrereqGroups::Find_Builtin_Group("RADAR") == -4, "RADAR maps to -4");
	Check(PrereqGroups::Find_Builtin_Group("TECH") == -5, "TECH maps to -5");
	Check(PrereqGroups::Find_Builtin_Group("GDIFACTORY") == -6, "GDIFACTORY maps to -6");
	Check(PrereqGroups::Find_Builtin_Group("NODFACTORY") == -7, "NODFACTORY maps to -7");
	Check(PrereqGroups::Find_Builtin_Group("CUSTOM") == 0, "unknown group returns 0");

	// Custom group encode/decode round-trip and lookup.
	Check(PrereqGroups::Encode_Custom_Group(0) == -100, "index 0 encodes to -100");
	Check(PrereqGroups::Encode_Custom_Group(5) == -105, "index 5 encodes to -105");
	Check(PrereqGroups::Is_Custom_Group(-100) && PrereqGroups::Is_Custom_Group(-105), "custom codes detected");
	Check(!PrereqGroups::Is_Custom_Group(-1) && !PrereqGroups::Is_Custom_Group(-7) && !PrereqGroups::Is_Custom_Group(0), "built-in and positive codes rejected as custom");
	Check(PrereqGroups::Decode_Custom_Group(-105) == 5, "decode round-trips index 5");

	std::vector<PrereqGroups::CustomGroup> groups = {
		{"SuperTech", {10, 20}},
		{"AirSupport", {30}}
	};
	Check(PrereqGroups::Find_Custom_Group(groups, "supertech") == -100, "custom lookup is case-insensitive");
	Check(PrereqGroups::Find_Custom_Group(groups, "AIRSUPPORT") == -101, "second custom group lookup works");
	Check(PrereqGroups::Find_Custom_Group(groups, "Missing") == 0, "missing custom group returns 0");

	// Satisfaction via active building OR upgrade callback, and empty list handling.
	int const members[2] = {10, 20};
	Check(!PrereqGroups::Is_Group_Satisfied(nullptr, 0, [](int) { return(true); }), "null/empty group is unsatisfied");
	Check(!PrereqGroups::Is_Group_Satisfied(members, 0, [](int) { return(true); }), "zero-count group is unsatisfied");
	Check(!PrereqGroups::Is_Group_Satisfied(members, 2, [](int) { return(false); }), "group fails when no member held");
	Check(PrereqGroups::Is_Group_Satisfied(members, 2, [](int id) { return(id == 20); }), "group succeeds when second member (e.g., upgrade) held");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
