/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "opportunityfire.h"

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

}

int main()
{
	// Full 16-case truth table for (opportunity_fire, has_target, can_passive_acquire, is_suicide).
	for (int i = 0; i < 16; i++) {
		bool const opt = (i & 1) != 0;
		bool const has_target = (i & 2) != 0;
		bool const passive = (i & 4) != 0;
		bool const suicide = (i & 8) != 0;
		bool const expected = opt && !has_target && passive && !suicide;
		Check(OpportunityFire::Allows_Scan(opt, has_target, passive, suicide) == expected, "opportunity fire truth-table entry matches");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
