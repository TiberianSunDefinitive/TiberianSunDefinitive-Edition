/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "harvesterquarry.h"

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
	Check(HarvesterQuarry::QUARRY_INDEX == 10, "quarry index matches QUARRY_HARVESTERS_ONLY");
	Check(HarvesterQuarry::Is_Only_Harvesters(10), "index 10 selects harvesters-only quarry");
	for (int q = -1; q < 10; q++) {
		Check(!HarvesterQuarry::Is_Only_Harvesters(q), "lower quarry index is not harvesters-only");
	}
	Check(!HarvesterQuarry::Is_Only_Harvesters(11), "higher quarry index is not harvesters-only");

	Check(HarvesterQuarry::Accepts_Target(true, true), "harvester unit accepted");
	Check(!HarvesterQuarry::Accepts_Target(true, false), "non-harvester unit rejected");
	Check(!HarvesterQuarry::Accepts_Target(false, true), "non-unit flagged harvester rejected");
	Check(!HarvesterQuarry::Accepts_Target(false, false), "non-unit non-harvester rejected");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
