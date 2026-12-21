/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cratetally.h"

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
	Check(!CrateTally::Should_Count_Pickup(false, false), "campaign without tracker is not counted");
	Check(!CrateTally::Should_Count_Pickup(false, true), "campaign with tracker is not counted");
	Check(!CrateTally::Should_Count_Pickup(true, false), "skirmish/network without tracker is not counted");
	Check(CrateTally::Should_Count_Pickup(true, true), "skirmish/network with tracker is counted");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
