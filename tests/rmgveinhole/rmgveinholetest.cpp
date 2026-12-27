/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "rmgveinhole.h"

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
	// Default matches stock: temperate enabled, snow disabled. Pacific Northwest follows temperate.
	Check(RMGVeinhole::Default_For_Theater(THEATER_TEMPERATE), "temperate defaults to veinholes enabled");
	Check(!RMGVeinhole::Default_For_Theater(THEATER_SNOW), "snow defaults to veinholes disabled");
	Check(RMGVeinhole::Default_For_Theater(THEATER_PACIFICNW), "pacific northwest defaults to veinholes enabled");

	// Should_Generate honors overrides and falls back when omitted.
	Check(RMGVeinhole::Should_Generate(false, false, THEATER_TEMPERATE), "omitted temperate generates veinholes");
	Check(!RMGVeinhole::Should_Generate(false, true, THEATER_SNOW), "omitted snow skips veinholes");
	Check(!RMGVeinhole::Should_Generate(true, false, THEATER_TEMPERATE), "explicit false disables temperate veinholes");
	Check(RMGVeinhole::Should_Generate(true, true, THEATER_SNOW), "explicit true enables snow veinholes");
	Check(!RMGVeinhole::Should_Generate(true, false, THEATER_PACIFICNW), "explicit false disables pacific northwest veinholes");

	Check(RMGVeinhole::Start_Distance(0, 200) == 25 && RMGVeinhole::Start_Distance(149, 200) == 25, "a veinhole first keeps 25 cells from the starts");
	Check(RMGVeinhole::Start_Distance(150, 200) == 16 && RMGVeinhole::Start_Distance(199, 200) == 16, "the last tries take a place just clear of a base");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
