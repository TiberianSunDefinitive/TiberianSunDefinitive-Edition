/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tibworklimit.h"

#include <climits>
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
	// Sanitize defaults and upper bound.
	Check(TibWorkLimit::Sanitize_Spread_Limit(0) == 25, "zero spread limit resets to default 25");
	Check(TibWorkLimit::Sanitize_Spread_Limit(-10) == 25, "negative spread limit resets to default 25");
	Check(TibWorkLimit::Sanitize_Spread_Limit(12) == 12, "valid spread limit preserved");
	Check(TibWorkLimit::Sanitize_Spread_Limit(999999) == TibWorkLimit::MAX_WORK_LIMIT, "excessive spread limit clamps to max");

	Check(TibWorkLimit::Sanitize_Growth_Limit(0) == 50, "zero growth limit resets to default 50");
	Check(TibWorkLimit::Sanitize_Growth_Limit(-3) == 50, "negative growth limit resets to default 50");
	Check(TibWorkLimit::Sanitize_Growth_Limit(100) == 100, "valid growth limit preserved");
	Check(TibWorkLimit::Sanitize_Growth_Limit(999999) == TibWorkLimit::MAX_WORK_LIMIT, "excessive growth limit clamps to max");

	// Exact parity with stock std::min(25/50, std::max(5, (int)(q * pct))) at defaults.
	Check(TibWorkLimit::Compute_Pass_Cap(10, 0.1, 25) == 5, "small queue floors at 5 with default spread max");
	Check(TibWorkLimit::Compute_Pass_Cap(120, 0.1, 25) == 12, "mid queue matches truncated q * pct");
	Check(TibWorkLimit::Compute_Pass_Cap(1000, 0.1, 25) == 25, "large queue caps at default spread max 25");
	Check(TibWorkLimit::Compute_Pass_Cap(1000, 0.1, 50) == 50, "large queue caps at default growth max 50");
	Check(TibWorkLimit::Compute_Pass_Cap(300, 0.1, 50) == 30, "mid queue matches growth cap 30");

	// Limits below 5 lower the floor cleanly instead of exceeding max_limit.
	Check(TibWorkLimit::Compute_Pass_Cap(100, 0.5, 3) == 3, "limit below 5 caps work at 3");
	Check(TibWorkLimit::Compute_Pass_Cap(1, 0.1, 3) == 3, "limit below 5 uses max_limit as floor");
	Check(TibWorkLimit::Compute_Pass_Cap(100, 0.5, 0) == 1, "zero max_limit clamps safely to 1");

	// Non-finite, negative, zero, and huge overflow inputs stay safe.
	double const nan = std::numeric_limits<double>::quiet_NaN();
	double const inf = std::numeric_limits<double>::infinity();
	Check(TibWorkLimit::Compute_Pass_Cap(0, 0.5, 25) == 5, "empty queue returns min floor");
	Check(TibWorkLimit::Compute_Pass_Cap(100, -0.5, 25) == 5, "negative percentage returns min floor");
	Check(TibWorkLimit::Compute_Pass_Cap(100, nan, 25) == 5, "NaN percentage returns min floor");
	Check(TibWorkLimit::Compute_Pass_Cap(100, inf, 25) == 5, "infinite percentage returns min floor");
	Check(TibWorkLimit::Compute_Pass_Cap(INT_MAX, 100.0, 200) == 200, "huge product caps without integer overflow");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
