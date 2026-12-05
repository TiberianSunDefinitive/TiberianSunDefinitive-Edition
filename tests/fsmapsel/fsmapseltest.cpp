/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins when a won Firestorm mission leads to the mission selection map, which map names are
// Firestorm missions, when CABAL stops speaking on the Nod map, and which briefing voices play.

#include <cstdio>

#include "fsmapsel.h"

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
	Check(Firestorm_Map_Shown(true, true, true), "Firestorm map, skip flag, option on: shown");
	Check(!Firestorm_Map_Shown(false, true, true), "Firestorm map, skip flag, option off: skipped");
	Check(!Firestorm_Map_Shown(true, false, true), "base game map with skip flag keeps skipping");
	Check(Firestorm_Map_Shown(false, false, false), "a map without the skip flag shows the map");
	Check(Firestorm_Map_Shown(false, true, false), "a Firestorm map without the skip flag shows the map");

	Check(Firestorm_Mission_Number("FSGDI01") == 1, "FSGDI01 is mission 1");
	Check(Firestorm_Mission_Number("fsnod09.map") == 9, "fsnod09.map is mission 9");
	Check(Firestorm_Mission_Number("GDI5A") == 0, "GDI5A is not a Firestorm mission");
	Check(Firestorm_Mission_Number("FSGDI") == 0, "a name with no number is not a mission");
	Check(Firestorm_Mission_Number(nullptr) == 0, "no name is not a mission");

	Check(!Firestorm_Cabal_Hostile("FSNOD04"), "CABAL still speaks for Nod mission 4");
	Check(Firestorm_Cabal_Hostile("FSNOD05"), "CABAL has turned by Nod mission 5");
	Check(Firestorm_Cabal_Hostile("FSNOD09"), "CABAL is hostile in Nod mission 9");
	Check(!Firestorm_Cabal_Hostile("FSGDI08"), "GDI missions never change speaker");
	Check(!Firestorm_Cabal_Hostile(nullptr), "no map, no change");

	Check(!Firestorm_Map_Brief_Shown("FSGDI02.MAP"), "FSGDI02 suppresses the map briefing panel");
	Check(!Firestorm_Map_Brief_Shown("fsnod05"), "fsnod05 suppresses the map briefing panel");
	Check(Firestorm_Map_Brief_Shown("GDI2A.MAP"), "base game mission keeps its map briefing panel");
	Check(Firestorm_Map_Brief_Shown(nullptr), "non-Firestorm fallback keeps the briefing panel");

	Check(Briefing_Voice_Allowed("GDI-01.AUD", false), "an original voice over always plays");
	Check(!Briefing_Voice_Allowed("Speech\\EVA\\FSMAP_GDI02.wav", true), "Firestorm map EVA line stays disabled");
	Check(!Briefing_Voice_Allowed("Speech\\CABAL\\FSMAP_NOD02.wav", true), "Firestorm map CABAL line stays disabled");
	Check(!Briefing_Voice_Allowed("Speech\\EVA\\MISSION_WIN.wav", false), "a loose EVA line follows the announcer option");
	Check(Briefing_Voice_Allowed("Speech\\EVA\\MISSION_WIN.wav", true), "a loose EVA line plays with the option on");
	Check(!Briefing_Voice_Allowed("", true), "an empty name never plays");
	Check(!Briefing_Voice_Allowed(nullptr, true), "no name never plays");

	std::printf("%s\n", Failures == 0 ? "All checks passed" : "Some checks failed");
	return(Failures == 0 ? 0 : 1);
}
