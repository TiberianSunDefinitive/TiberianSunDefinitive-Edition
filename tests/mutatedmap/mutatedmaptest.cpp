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

static MutatedMap::Counts Map(int cells, int crystal, int swamp, int mold, int flora)
{
	MutatedMap::Counts c;
	c.Cells = cells;
	c.Crystal = crystal;
	c.Swamp = swamp;
	c.Mold = mold;
	c.Flora = flora;
	return(c);
}

int main()
{
	using namespace MutatedMap;

	Check(!Is_Mutated(Counts(), false), "an empty map is not mutated");
	Check(Share_Permille(Counts()) == 0, "an empty map has no share");
	Check(Is_Mutated(Map(1000, 5, 0, 0, 0), false), "5 crystal cells in 1000 is mutated");
	Check(Is_Mutated(Map(1000, 0, 5, 0, 0), false), "5 swamp cells in 1000 is mutated");
	Check(Is_Mutated(Map(1000, 0, 0, 5, 0), false), "5 blue mold cells in 1000 is mutated");
	Check(Is_Mutated(Map(1000, 3, 0, 2, 0), false), "5 per 1000 across crystal and blue mold is mutated");
	Check(Is_Mutated(Map(1000, 1, 0, 0, 4), false), "5 per 1000 with mutated ground + FONA flora is mutated");
	Check(!Is_Mutated(Map(1000, 4, 0, 0, 0), false), "under 5 per 1000 is not mutated");
	Check(!Is_Mutated(Map(1000, 0, 0, 0, 10), false), "FONA flora alone without mutated ground stays Temperate");
	Check(!Is_Mutated(Map(1000, 500, 0, 0, 0), true), "a snow map is never a mutated land");
	Check(!Is_Mutated_Ground(Map(1000, 1, 0, 0, 4), false), "the ground verdict leaves out flora that can be destroyed");
	Check(Is_Mutated_Ground(Map(1000, 1, 0, 0, 4), false) == Is_Mutated_Ground(Map(1000, 1, 0, 0, 0), false), "destroying flora does not change the ground verdict");
	Check(Is_Mutated_Ground(Map(1000, 3, 1, 1, 9), false), "5 per 1000 of mutated ground is mutated whatever the flora");
	Check(!Is_Mutated_Ground(Map(1000, 5, 0, 0, 0), true), "the ground verdict keeps snow maps out");
	Check(Share_Permille(Map(2000, 10, 10, 5, 5)) == 15, "share sums Firestorm mutated cells per thousand");

	// Counts from the stock maps: Firestorm Mutated terrain maps vs vanilla TS maps (0 Firestorm mutated terrain).
	Check(Is_Mutated(Map(11625, 411, 108, 198, 62), false), "GDI 05: Dogma Day Afternoon");
	Check(Is_Mutated(Map(32065, 77, 0, 110, 8), false), "FS Nod 09 (mold + FONA + crystal)");
	Check(Is_Mutated(Map(26219, 201, 0, 125, 68), false), "Firestorm 1lworld7");
	Check(Is_Mutated(Map(27860, 206, 0, 0, 44), false), "Firestorm 3tweak10 (crystal + FONA)");
	Check(Is_Mutated(Map(7740, 103, 18, 195, 42), false), "Firestorm tiers");
	Check(Is_Mutated(Map(39875, 114, 205, 333, 41), false), "Firestorm cityscape");
	Check(Is_Mutated(Map(12510, 100, 6, 0, 0), false), "Party Crashers (Firestorm crystal/swamp >= 5 permille)");
	Check(!Is_Mutated(Map(31125, 0, 0, 0, 0), false), "Grand Canyon (vanilla TS map stays Temperate)");
	Check(!Is_Mutated(Map(19900, 0, 0, 0, 0), false), "Sinkholes (vanilla TS map stays Temperate)");
	Check(!Is_Mutated(Map(20856, 0, 0, 0, 0), false), "Capture Umagon (vanilla TS map stays Temperate)");
	Check(!Is_Mutated(Map(31125, 0, 0, 0, 0), false), "Seismic (vanilla TS map stays Temperate)");
	Check(!Is_Mutated(Map(14520, 0, 0, 0, 0), false), "Destroy Radar Array (vanilla TS map stays Temperate)");
	Check(!Is_Mutated(Map(37045, 0, 0, 0, 76), false), "River Raid (flora only stays Temperate)");
	Check(!Is_Mutated(Map(5985, 0, 0, 0, 0), false), "Reinforce Phoenix Base (none)");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
