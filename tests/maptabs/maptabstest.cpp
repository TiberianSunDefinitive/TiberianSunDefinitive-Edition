/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The map tabs of the match setup (maptabs.h): what each switch selects, the keys' walk and the fresh seed.

#include "maptabs.h"

#include <cstdio>

using namespace MapTabs;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) ++Failures;
}


static void Test_Pick(void)
{
	int const RANDOM = 40;
	Check(Pick(TAB_RANDOM, 7, RANDOM, 7, 0) == RANDOM, "Random map selects the generated map when one is built");
	Check(Pick(TAB_RANDOM, 7, -1, 7, 0) == -1, "Random map selects nothing when none is built");
	Check(Pick(TAB_MAPS, RANDOM, RANDOM, 7, 0) == 7, "Maps goes back to the map last chosen there");
	Check(Pick(TAB_MAPS, -1, -1, 7, 0) == 7, "Maps does so from an empty Random map tab too");
	Check(Pick(TAB_MAPS, RANDOM, RANDOM, -1, 3) == 3, "with none chosen there it takes the first one listed");
	Check(Pick(TAB_MAPS, RANDOM, RANDOM, RANDOM, 3) == 3, "the generated map is never taken for one of the list");
	Check(Pick(TAB_MAPS, -1, -1, -1, -1) == -1, "an empty list selects nothing");
	Check(Pick(TAB_MAPS, 9, RANDOM, 7, 0) == 9, "Maps keeps a map of the list that is selected already");
}


static void Test_Mode(void)
{
	Check(Takes(true, 0, 8) && Takes(true, 4, 4) && Takes(true, 4, 0), "a mode takes an offered map within its limit, or of any size without one");
	Check(!Takes(true, 4, 6), "Duel refuses a map for more than four");
	Check(!Takes(false, 0, 4), "Horde refuses a map that is not on its list");
	Check(Pick(TAB_RANDOM, 7, Takes(false, 0, 4) ? 40 : -1, 7, 0) == -1, "a built map the mode refuses is not selected by its tab");
	Check(Fallback(3, 5) == 3 && Fallback(-1, 5) == 5 && Fallback(-1, -1) == -1, "with every map of the mode filtered out its first one is taken");
}


static void Test_Opening(void)
{
	Check(Tab_Of(40, 40) == TAB_RANDOM && Tab_Of(7, 40) == TAB_MAPS && Tab_Of(7, -1) == TAB_MAPS, "the tab follows the selected map");
	Check(Tab_Of(-1, -1) == TAB_MAPS, "with nothing selected and nothing built it is Maps");
	Check(Built(true, true, false) && Built(true, false, true), "a remembered random map counts as built, and so does one of these settings");
	Check(!Built(true, false, false) && !Built(false, true, true), "another page's map does not, nor does a missing file");
}


static void Test_Focus(void)
{
	Check(Step_Focus(FOCUS_NONE, 1, 2) == FOCUS_SETTINGS && Step_Focus(FOCUS_SETTINGS, 1, 2) == FOCUS_NEW_MAP
		&& Step_Focus(FOCUS_NEW_MAP, 1, 2) == FOCUS_SAVED, "down walks SETTINGS, NEW MAP, the saved maps");
	Check(Step_Focus(FOCUS_SAVED + 1, 1, 2) == FOCUS_SAVED + 1, "it stops at the last saved map");
	Check(Step_Focus(FOCUS_NEW_MAP, 1, 0) == FOCUS_NEW_MAP, "or at NEW MAP when none is saved");
	Check(Step_Focus(FOCUS_SETTINGS, -1, 2) == FOCUS_NONE && Step_Focus(FOCUS_NONE, -1, 2) == FOCUS_NONE, "up from SETTINGS leaves the tab");
}


static void Test_Seed(void)
{
	bool differs = true;
	bool in_range = true;
	for (unsigned ticks = 0; ticks < 200000u; ticks += 37u) {
		int const first = Fresh_Seed(ticks, -1);
		int const second = Fresh_Seed(ticks, first);
		differs = differs && first != second;
		in_range = in_range && first >= 0 && first <= 65535 && second >= 0 && second <= 65535;
	}
	Check(differs, "a new map's seed differs from the present one, the same tick included");
	Check(in_range, "and lies between 0 and 65535");
}


int main(void)
{
	Test_Pick();
	Test_Mode();
	Test_Opening();
	Test_Focus();
	Test_Seed();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
