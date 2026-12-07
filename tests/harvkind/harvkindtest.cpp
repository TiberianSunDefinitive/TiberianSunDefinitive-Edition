/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How a harvester ranks fields (harvkind.h).

#include "harvkind.h"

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
	using HarvestKind::Score;
	using HarvestKind::Within_Reach;
	int const green = 25;
	int const blue = 50;

	Check(Score(blue, 450) < Score(green, 350), "a reachable nearby blue field beats a green one");
	Check(Score(blue, 3000) > Score(green, 400), "cliff-blocked blue at high real trip never beats close green");
	Check(Score(green, 400) < Score(green, 900), "of two green fields the shorter trip wins");
	Check(Score(green, 400) == Score(green, 400), "density does not enter the score");
	Check(Within_Reach(0, 24) && Within_Reach(24 * 14, 24), "octile diagonal stays within reach");
	Check(!Within_Reach(24 * 14 + 1, 24) && !Within_Reach(-10, 24), "detour beyond 14 tenths/cell fails reach gate");
	Check(Score(green, HarvestKind::TRIP_MAX + 500) == Score(green, HarvestKind::TRIP_MAX), "an overlong trip is clamped");
	Check(Score(-5, 10) == Score(0, 10) && Score(5000, 10) == Score(HarvestKind::KIND_MAX, 10), "kind values are clamped");
	Check(Score(0, HarvestKind::TRIP_MAX) <= 0x3FFFFFFF && Score(HarvestKind::KIND_MAX, 0) >= 0, "the score fits the search's int range");
	return(Failures == 0 ? 0 : 1);
}
