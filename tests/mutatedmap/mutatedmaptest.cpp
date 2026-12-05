/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The mutated-land rule's pure logic (mutatedmap.h), with the counts of stock maps as read from their files.

#include "mutatedmap.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static MutatedMap::Counts Map(int cells, int crystal, int swamp, int mold, int flora, int veins)
{
	MutatedMap::Counts c;
	c.Cells = cells;
	c.Crystal = crystal;
	c.Swamp = swamp;
	c.Mold = mold;
	c.Flora = flora;
	c.Veins = veins;
	return(c);
}

int main()
{
	using namespace MutatedMap;

	Check(!Is_Mutated(Counts(), false), "an empty map is not mutated");
	Check(Share_Permille(Counts()) == 0, "an empty map has no share");
	Check(Is_Mutated(Map(1000, 10, 0, 0, 0, 0), false), "1 cell in 100 is mutated");
	Check(!Is_Mutated(Map(1000, 9, 0, 0, 0, 0), false), "just under 1 cell in 100 is not");
	Check(Is_Mutated(Map(1000, 2, 2, 2, 2, 2), false), "every kind counts toward the share");
	Check(!Is_Mutated(Map(1000, 500, 0, 0, 0, 0), true), "a snow map is never a mutated land");
	Check(Share_Permille(Map(2000, 30, 0, 0, 0, 7)) == 18, "the share is per thousand cells");

	// Counts from the stock maps (see the lane's progress notes): Firestorm's crystal lands, a Tiberian Sun
	// veinhole map, and maps that hold only a little of either.
	Check(Is_Mutated(Map(11625, 411, 108, 198, 62, 1133), false), "GDI 05: Dogma Day Afternoon");
	Check(Is_Mutated(Map(19900, 0, 0, 0, 0, 751), false), "Sinkholes (veinholes)");
	Check(Is_Mutated(Map(20856, 0, 0, 0, 0, 219), false), "Capture Umagon (veinhole)");
	Check(!Is_Mutated(Map(12510, 100, 6, 0, 0, 0), false), "Party Crashers (a little crystal)");
	Check(!Is_Mutated(Map(14520, 0, 0, 0, 0, 52), false), "Destroy Radar Array (one small vein field)");
	Check(!Is_Mutated(Map(37045, 0, 0, 0, 76, 0), false), "River Raid (flora only)");
	Check(!Is_Mutated(Map(5985, 0, 0, 0, 0, 0), false), "Reinforce Phoenix Base (none)");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
