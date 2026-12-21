/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "crewcount.h"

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
	using namespace CrewCount;

	Check(DEFAULT_COUNT == 1, "default crew count is 1");
	Check(Sanitize(0) == 0, "zero crew count preserved");
	Check(Sanitize(1) == 1, "default crew count preserved");
	Check(Sanitize(5) == 5, "custom crew count preserved");
	Check(Sanitize(MAX_COUNT) == MAX_COUNT, "max crew count preserved");
	Check(Sanitize(-4) == 0, "negative crew count clamps to 0");
	Check(Sanitize(100) == MAX_COUNT, "excessive crew count clamps to MAX_COUNT");

	Check(Survivor_Count(false, 5) == 0, "uncrewed type yields 0 survivors");
	Check(Survivor_Count(false, DEFAULT_COUNT) == 0, "uncrewed default yields 0 survivors");
	Check(Survivor_Count(true, DEFAULT_COUNT) == 1, "crewed default yields 1 survivor");
	Check(Survivor_Count(true, 0) == 0, "crewed with CrewCount=0 yields 0 survivors");
	Check(Survivor_Count(true, 4) == 4, "crewed with CrewCount=4 yields 4 survivors");
	Check(Survivor_Count(true, -3) == 0, "crewed with negative CrewCount yields 0");
	Check(Survivor_Count(true, 999) == MAX_COUNT, "crewed with huge CrewCount clamps");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
