/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "huntertarget.h"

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
	// Full 16-case truth table for (is_human, is_legal, is_dropship, is_ai_legal).
	for (int i = 0; i < 16; i++) {
		bool const is_human = (i & 1) != 0;
		bool const is_legal = (i & 2) != 0;
		bool const is_drop = (i & 4) != 0;
		bool const is_ai_legal = (i & 8) != 0;
		bool const expected = (is_legal || is_drop) && (is_human || is_ai_legal);
		Check(HunterTarget::Is_Legal_Hunter_Target(is_human, is_legal, is_drop, is_ai_legal) == expected, "hunter-seeker truth-table entry matches");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
