/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// Water-entry splash filtering for hovering vs surface/amphibious units.

#include "watersplash.h"

#include <cstdio>

namespace {

using namespace WaterSplash;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

void Test_Hover_Exception(void)
{
	Check(Should_Skip_Unit_Water_Entry(SPEED_HOVER, true), "Hover MLRS with SPEED_HOVER and hover loco skips splash");
	Check(Should_Skip_Unit_Water_Entry(SPEED_HOVER, false), "Floater/hover SpeedType skips splash");
	Check(Should_Skip_Unit_Water_Entry(SPEED_WHEEL, true), "hover locomotor skips splash even without SPEED_HOVER");
	Check(!Should_Skip_Unit_Water_Entry(SPEED_AMPHIBIOUS, false), "amphibious APC still splashes");
	Check(!Should_Skip_Unit_Water_Entry(SPEED_TRACK, false), "tracked unit splashes");
	Check(!Should_Skip_Unit_Water_Entry(SPEED_WHEEL, false), "wheeled unit splashes");
	Check(!Should_Skip_Unit_Water_Entry(SPEED_FOOT, false), "foot unit splashes");
}

}

int main(void)
{
	Test_Hover_Exception();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
