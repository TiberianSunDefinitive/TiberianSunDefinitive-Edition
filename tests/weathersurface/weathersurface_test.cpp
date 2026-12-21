/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Deterministic integer helpers for surface weathering, traction, lighting, fire, drift, and washout.

#include "weathersurface.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace WeatherSurface;

	// Step_Level ramp up, down, clamping, zero convergence.
	{
		int v = 0;
		for (int i = 0; i < 60; ++i) v = Step_Level(v, 1024, 15, 180, 1350);
		Check(v > 800 && v <= 1024, "Step_Level ramps up toward target");
		for (int i = 0; i < 600; ++i) v = Step_Level(v, 0, 15, 180, 1350);
		Check(v == 0, "Step_Level decays cleanly to zero");
		Check(Step_Level(500, 500, 10, 100, 100) == 500, "Step_Level holds steady at target");
	}

	// Mud_Speed_Permille & Snow_Speed_Permille.
	{
		Check(Mud_Speed_Permille(1024, 100) == 1000 && Snow_Speed_Permille(1024, 100) == 1000, "traction no-op at 100%");
		Check(Mud_Speed_Permille(256, 80) == 1000 && Snow_Speed_Permille(256, 75) == 1000, "traction threshold starts above 256");
		Check(Mud_Speed_Permille(1024, 82) == 820 && Snow_Speed_Permille(1024, 78) == 780, "traction reaches floor at full level");
		Check(Mud_Speed_Permille(640, 80) > 800 && Mud_Speed_Permille(640, 80) < 1000, "traction interpolates cleanly in mid-range");
	}

	// Night_Light_Relief.
	{
		Check(Night_Light_Relief(1024, 0, 75) == 1024, "unlit cell keeps full darkness penalty");
		Check(Night_Light_Relief(1024, 1024, 0) == 1024, "disabled light counter gives no relief");
		int const lit = Night_Light_Relief(1024, 1024, 75);
		Check(lit >= 250 && lit <= 265, "full artificial light removes configured share of night penalty");
		Check(Night_Light_Relief(512, 512, 100) < 512, "partial light gives partial relief");
	}

	// Wind_Fire_Bias_Permille.
	{
		int const down = Wind_Fire_Bias_Permille(2, 2, 1024);
		int const cross = Wind_Fire_Bias_Permille(2, 4, 1024);
		int const up = Wind_Fire_Bias_Permille(2, 6, 1024);
		Check(down > cross && cross == 1000 && up < cross, "fire bias downwind > crosswind == 1000 > upwind");
		Check(Wind_Fire_Bias_Permille(2, 2, 0) == 1000, "calm wind gives neutral fire bias");
	}

	// Wind_Arc_Drift.
	{
		int dx = 9, dy = 9;
		Wind_Arc_Drift(2, 1024, 60, 0, dx, dy);
		Check(dx == 0 && dy == 0, "arc drift zero when scale is 0");
		Wind_Arc_Drift(2, 0, 60, 100, dx, dy);
		Check(dx == 0 && dy == 0, "arc drift zero in calm wind");
		Wind_Arc_Drift(2, 1024, 60, 100, dx, dy);
		Check(dx > 0 && dy == 0 && dx <= 256, "east wind drifts arcing shots east within bound");
		Wind_Arc_Drift(0, 1024, 120, 200, dx, dy);
		Check(dx == 0 && dy < 0 && dy >= -256, "north wind drifts arcing shots north within bound");
	}

	// Gas_Wind_Step_Half.
	{
		bool ok = true;
		for (int ws = 0; ws <= 1024; ws += 64) {
			if (Gas_Wind_Step_Half(ws, 0) != 2) ok = false;
			int const h = Gas_Wind_Step_Half(ws, 100);
			if (h < 1 || h > 4) ok = false;
		}
		Check(ok, "Gas_Wind_Step_Half returns 2 when scale=0 and stays in 1..4");
		Check(Gas_Wind_Step_Half(0, 100) <= Gas_Wind_Step_Half(1024, 100), "Gas_Wind_Step_Half scales up with wind");
	}

	// Rain_Gas_Washout_Hit.
	{
		int dry_hits = 0, off_hits = 0, wet_hits = 0;
		bool det = true;
		for (int f = 0; f < 1000; ++f) {
			if (Rain_Gas_Washout_Hit(256, 50, f, 42u)) dry_hits++;
			if (Rain_Gas_Washout_Hit(1024, 0, f, 42u)) off_hits++;
			bool const a = Rain_Gas_Washout_Hit(1024, 50, f, 42u);
			bool const b = Rain_Gas_Washout_Hit(1024, 50, f, 42u);
			if (a != b) det = false;
			if (a) wet_hits++;
		}
		Check(dry_hits == 0 && off_hits == 0, "washout never hits below rain 256 or when percent is 0");
		Check(det && wet_hits > 350 && wet_hits < 650, "washout hits deterministically near configured rate in downpour");
	}

	std::printf("%s (%d failure%s)\n", Failures == 0 ? "PASSED" : "FAILED", Failures, Failures == 1 ? "" : "s");
	return Failures == 0 ? 0 : 1;
}
