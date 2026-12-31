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
	Check(Pick(TAB_CUSTOM, -1, RANDOM, 7, 0) == RANDOM, "Custom restores the generated map");
	Check(Pick(TAB_CUSTOM, 9, RANDOM, 7, 0) == 9, "Custom restores the last downloaded map");
	Check(Pick(TAB_CUSTOM, -1, -1, 7, 0) == -1, "An empty Custom tab never generates a map");
	Check(Pick(TAB_MAPS, 9, RANDOM, 7, 0) == 7, "Official restores its own map");
	Check(Pick(TAB_MAPS, 9, RANDOM, -1, 3) == 3, "Official falls back to the first visible map");
	Check(Pick(TAB_MAPS, 9, RANDOM, -1, -1) == -1, "An empty official list selects nothing");
	Check(List_Title("Grand Canyon (2-4)") == "Grand Canyon", "The player range does not repeat the seat count");
	Check(List_Title("Zone (B-4)") == "Zone (B-4)" && List_Title("Zone (2-4) Again") == "Zone (2-4) Again", "Other map names are unchanged");
}


static void Test_Mode(void)
{
	Check(Takes(true, 0, 8) && Takes(true, 4, 4) && Takes(true, 4, 0), "a mode takes an offered map within its limit, or of any size without one");
	Check(!Takes(true, 4, 6), "Duel refuses a map for more than four");
	Check(!Takes(false, 0, 4), "Horde refuses a map that is not on its list");
	Check(Pick(TAB_CUSTOM, -1, Takes(false, 0, 4) ? 40 : -1, 7, 0) == -1, "a built map the mode refuses is not selected by its tab");
	auto const duel = Random_Players(2, 2, 8, 4);
	auto const full = Random_Players(8, 2, 8, 0);
	auto const small = Random_Players(1, 1, 8, 0);
	auto const impossible = Random_Players(5, 2, 8, 4);
	Check(duel.Low == 2 && duel.High == 4, "Duel only rolls compatible maps");
	Check(full.Low == 8 && full.High == 8, "A full table keeps every player");
	Check(small.Low == 2 && small.High == 8, "The generator always needs at least two starts");
	Check(impossible.Low > impossible.High, "A mode conflict never silently closes players");
	Check(Fallback(3, 5) == 3 && Fallback(-1, 5) == 5 && Fallback(-1, -1) == -1, "with every map of the mode filtered out its first one is taken");
}


static void Test_Opening(void)
{
	Check(Tab_Of(40, 40, false) == TAB_CUSTOM && Tab_Of(7, 40, false) == TAB_MAPS && Tab_Of(7, -1, false) == TAB_MAPS, "the tab follows the selected map");
	Check(Tab_Of(5, -1, true) == TAB_CUSTOM, "Loose maps belong to Custom");
	Check(Tab_Of(-1, -1, false) == TAB_MAPS, "with nothing selected and nothing built it is Maps");
	Check(Built(true, true, false) && Built(true, false, true), "a remembered random map counts as built, and so does one of these settings");
	Check(!Built(true, false, false) && !Built(false, true, true), "another page's map does not, nor does a missing file");
}


static void Test_Focus(void)
{
	Check(Step_Focus(FOCUS_NONE, 1, 2) == FOCUS_GENERATOR && Step_Focus(FOCUS_GENERATOR, 1, 2) == FOCUS_NEW_MAP
		&& Step_Focus(FOCUS_NEW_MAP, 1, 2) == FOCUS_MAP, "down walks the generator, Random map, the custom list");
	Check(Step_Focus(FOCUS_MAP + 1, 1, 2) == FOCUS_MAP + 1, "it stops at the last saved map");
	Check(Step_Focus(FOCUS_NEW_MAP, 1, 0) == FOCUS_NEW_MAP, "or at Random map when the list is empty");
	Check(Step_Focus(FOCUS_GENERATOR, -1, 2) == FOCUS_NONE && Step_Focus(FOCUS_NONE, -1, 2) == FOCUS_NONE, "up from the generator leaves the tab");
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
