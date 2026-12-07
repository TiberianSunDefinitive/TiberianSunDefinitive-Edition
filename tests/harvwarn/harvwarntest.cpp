/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "harvwarn.h"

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

} // namespace

int main()
{
	HarvesterWarning::Reset();

	Check(HarvesterWarning::Throttle_Frames(0.0) == 0 && HarvesterWarning::Throttle_Frames(-1.0) == 0,
		"non-positive throttle maps to zero frames");
	Check(HarvesterWarning::Throttle_Frames(0.5) == 450,
		"half-minute throttle maps to 450 simulation frames");

	Check(HarvesterWarning::Should_Alert(100, 0.0), "zero throttle always permits alerts");
	HarvesterWarning::Record_Alert(100);
	Check(HarvesterWarning::Should_Alert(100, 0.0) && HarvesterWarning::Should_Alert(101, 0.0),
		"zero throttle stays unthrottled even immediately after recording");

	HarvesterWarning::Reset();
	double const ten_seconds_in_minutes = 150.0 / 900.0; // 150 frames
	Check(HarvesterWarning::Should_Alert(100, ten_seconds_in_minutes), "first alert passes cooldown check");
	HarvesterWarning::Record_Alert(100);
	Check(!HarvesterWarning::Should_Alert(249, ten_seconds_in_minutes), "alert suppressed inside cooldown window");
	Check(HarvesterWarning::Should_Alert(250, ten_seconds_in_minutes), "alert allowed once cooldown expires");

	// Scenario restart safeguard when Frame drops below LastFrame without Reset().
	Check(HarvesterWarning::Should_Alert(5, ten_seconds_in_minutes),
		"lower frame resets stale LastFrame cleanly across scenario loads");
	HarvesterWarning::Record_Alert(5);
	Check(!HarvesterWarning::Should_Alert(50, ten_seconds_in_minutes),
		"cooldown resumes cleanly from new scenario frame");
	HarvesterWarning::Reset();
	Check(HarvesterWarning::Should_Alert(50, ten_seconds_in_minutes),
		"Reset clears cooldown immediately");

	std::printf("\n%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
