/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "dontscoretally.h"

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
	auto normal = DontScoreTally::Evaluate(false);
	Check(normal.AwardVeterancy, "normal victim awards veterancy");
	Check(normal.AwardScore, "normal victim awards score");
	Check(normal.RecordKillerTally, "normal victim increments killer tally");
	Check(normal.RecordVictimLoss, "normal victim records owner loss");

	auto suppressed = DontScoreTally::Evaluate(true);
	Check(!suppressed.AwardVeterancy, "DontScore victim suppresses veterancy");
	Check(!suppressed.AwardScore, "DontScore victim suppresses score");
	Check(!suppressed.RecordKillerTally, "DontScore victim suppresses killer tally");
	Check(suppressed.RecordVictimLoss, "DontScore victim preserves owner loss");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
