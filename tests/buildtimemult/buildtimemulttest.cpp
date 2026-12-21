/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "buildtimemult.h"

#include <climits>
#include <cmath>
#include <cstdio>
#include <limits>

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
	double const nan = std::numeric_limits<double>::quiet_NaN();
	double const inf = std::numeric_limits<double>::infinity();

	// Sanitize edge cases.
	Check(BuildTimeMult::Sanitize(1.0) == 1.0, "sanitize preserves default 1.0");
	Check(BuildTimeMult::Sanitize(0.5) == 0.5, "sanitize preserves valid fraction");
	Check(BuildTimeMult::Sanitize(0.0) == 1.0, "sanitize resets 0.0 to 1.0");
	Check(BuildTimeMult::Sanitize(-2.5) == 1.0, "sanitize resets negative to 1.0");
	Check(BuildTimeMult::Sanitize(nan) == 1.0, "sanitize resets NaN to 1.0");
	Check(BuildTimeMult::Sanitize(inf) == 1.0, "sanitize resets +inf to 1.0");
	Check(BuildTimeMult::Sanitize(-inf) == 1.0, "sanitize resets -inf to 1.0");
	Check(BuildTimeMult::Sanitize(5000.0) == BuildTimeMult::MAX_MULTIPLIER, "sanitize caps at MAX_MULTIPLIER");

	// Exact integer pass-through at default 1.0 and non-positive base times.
	Check(BuildTimeMult::Apply(100, 1.0) == 100, "default multiplier leaves base time unchanged");
	Check(BuildTimeMult::Apply(INT_MAX, 1.0) == INT_MAX, "default multiplier preserves INT_MAX exactly");
	Check(BuildTimeMult::Apply(0, 2.5) == 0, "zero base time stays 0");
	Check(BuildTimeMult::Apply(-10, 2.5) == -10, "negative base time stays unchanged");

	// Normal scaling, truncation, minimum floor of 1, overflow cap, and invalid multipliers.
	Check(BuildTimeMult::Apply(100, 2.5) == 250, "2.5x scales 100 to 250");
	Check(BuildTimeMult::Apply(100, 0.25) == 25, "0.25x scales 100 to 25");
	Check(BuildTimeMult::Apply(3, 0.5) == 1, "fractional result truncates to 1");
	Check(BuildTimeMult::Apply(10, 0.01) == 1, "tiny positive result floors at 1");
	Check(BuildTimeMult::Apply(10000000, 500.0) == INT_MAX, "overflowing product clamps to INT_MAX");
	Check(BuildTimeMult::Apply(100, 2000.0) == 100000, "multiplier above max caps at 1000x");
	Check(BuildTimeMult::Apply(100, 0.0) == 100, "zero multiplier falls back to 1.0");
	Check(BuildTimeMult::Apply(100, -1.0) == 100, "negative multiplier falls back to 1.0");
	Check(BuildTimeMult::Apply(100, nan) == 100, "NaN multiplier falls back to 1.0");
	Check(BuildTimeMult::Apply(100, inf) == 100, "infinite multiplier falls back to 1.0");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
