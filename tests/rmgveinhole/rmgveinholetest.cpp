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
	// Default matches stock: temperate enabled, snow and other theaters disabled.
	Check(RMGVeinhole::Default_For_Theater(0, 0), "temperate defaults to veinholes enabled");
	Check(!RMGVeinhole::Default_For_Theater(1, 0), "snow defaults to veinholes disabled");
	Check(!RMGVeinhole::Default_For_Theater(2, 0), "other theaters default to veinholes disabled");

	// Should_Generate honors overrides and falls back when omitted.
	Check(RMGVeinhole::Should_Generate(false, false, 0, 0), "omitted temperate generates veinholes");
	Check(!RMGVeinhole::Should_Generate(false, true, 1, 0), "omitted snow skips veinholes");
	Check(!RMGVeinhole::Should_Generate(true, false, 0, 0), "explicit false disables temperate veinholes");
	Check(RMGVeinhole::Should_Generate(true, true, 1, 0), "explicit true enables snow veinholes");
	Check(RMGVeinhole::Should_Generate(true, true, 2, 0), "explicit true enables custom theater veinholes");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
