/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "jumpjetconfig.h"

#include <cmath>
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

bool Near(double a, double b)
{
	return(std::fabs(a - b) < 1e-9);
}

}

int main()
{
	using namespace JumpjetConfig;

	Check(Effective_Turn_Rate(UNSET_INT, 8) == 8, "turn rate falls back to rule");
	Check(Effective_Turn_Rate(16, 8) == 16, "turn rate override wins");
	Check(Effective_Turn_Rate(-4, 8) == 0, "negative turn rate clamps to zero");

	Check(Effective_Speed(UNSET_INT, 14) == 14, "speed falls back to rule");
	Check(Effective_Speed(22, 14) == 22, "speed override wins");
	Check(Effective_Speed(-10, 14) == 0, "negative speed clamps to zero");

	Check(Near(Effective_Climb(UNSET_DOUBLE, 5.0), 5.0), "climb falls back to rule");
	Check(Near(Effective_Climb(9.5, 5.0), 9.5), "climb override wins");
	Check(Near(Effective_Climb(-2.0, 5.0), 0.0), "negative climb clamps to zero");

	Check(Effective_Cruise_Height(UNSET_INT, 500) == 500, "cruise height falls back to rule");
	Check(Effective_Cruise_Height(800, 500) == 800, "cruise height override wins");
	Check(Effective_Cruise_Height(-100, 500) == 1, "a cruise height below one counts as one");

	Check(Near(Effective_Acceleration(UNSET_DOUBLE, 2.0), 2.0), "acceleration falls back to rule");
	Check(Near(Effective_Acceleration(4.25, 2.0), 4.25), "acceleration override wins");
	Check(Near(Effective_Acceleration(-1.0, 2.0), 0.0), "negative acceleration clamps to zero");

	Check(Near(Effective_Wobbles_Per_Second(false, UNSET_DOUBLE, 0.15), 0.15), "wobbles per second falls back to rule");
	Check(Near(Effective_Wobbles_Per_Second(false, 0.5, 0.15), 0.5), "wobbles per second override wins");
	Check(Near(Effective_Wobbles_Per_Second(false, -1.0, 0.15), 0.0), "negative wobbles per second clamps to zero");
	Check(Near(Effective_Wobbles_Per_Second(true, 0.5, 0.15), 0.0), "no-wobbles zeroes wobbles per second");

	Check(Effective_Wobble_Deviation(false, UNSET_INT, 45) == 45, "wobble deviation falls back to rule");
	Check(Effective_Wobble_Deviation(false, 12, 45) == 12, "wobble deviation override wins");
	Check(Effective_Wobble_Deviation(true, 12, 45) == 0, "no-wobbles zeroes wobble deviation");

	Check(Effective_Cloak_Detection_Radius(UNSET_INT, 2) == 2, "cloak radius falls back to rule");
	Check(Effective_Cloak_Detection_Radius(0, 2) == 0, "cloak radius zero overrides rule");
	Check(Effective_Cloak_Detection_Radius(4, 2) == 4, "cloak radius positive overrides rule");
	Check(Effective_Cloak_Detection_Radius(-1, 2) == -1, "cloak radius negative disables loop");

	Check(Near(Speed_Fraction(7.0, 14), 0.5), "speed fraction normal ratio");
	Check(Near(Speed_Fraction(7.0, 0), 0.0), "speed fraction avoids divide by zero");

	Check(Near(Wobble_Step(false, UNSET_DOUBLE, 0.0), 0.0), "zero wobbles per second yields zero step");
	Check(Near(Wobble_Step(true, 1.0, 1.0), 0.0), "no-wobbles yields zero step");
	Check(Near(Wobble_Step(false, 1.5, 0.15), TWO_PI / 10.0), "wobble step matches 2pi / (15 / wps)");

	Check(!Has_Custom_Config(UNSET_INT, UNSET_INT, UNSET_DOUBLE, UNSET_INT, UNSET_DOUBLE, UNSET_DOUBLE, UNSET_INT, UNSET_INT, false), "all unset reports no custom config");
	Check(Has_Custom_Config(UNSET_INT, UNSET_INT, UNSET_DOUBLE, UNSET_INT, UNSET_DOUBLE, UNSET_DOUBLE, UNSET_INT, UNSET_INT, true), "no-wobbles reports custom config");
	Check(Has_Custom_Config(12, UNSET_INT, UNSET_DOUBLE, UNSET_INT, UNSET_DOUBLE, UNSET_DOUBLE, UNSET_INT, UNSET_INT, false), "single override reports custom config");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
