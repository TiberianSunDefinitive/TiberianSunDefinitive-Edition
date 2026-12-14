/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Covers neutral/tech structure hover labels, damaged ruin sparking rules, and rear bracket depth encoding.

#include "hudaudiologic.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-68s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace HudAudioLogic;

	// Item 20: Passive/neutral house detection and tech-structure hover name retention.
	Check(Is_Passive_Or_Neutral_House(true, false, false, "GDI"), "multiplay passive house detected");
	Check(Is_Passive_Or_Neutral_House(false, true, false, "GDI"), "HOUSE_NEUTRAL detected");
	Check(Is_Passive_Or_Neutral_House(false, false, true, "Civilian"), "SIDE_CIVILIAN detected");
	Check(Is_Passive_Or_Neutral_House(false, false, false, "Special"), "Special house name detected case-insensitively");
	Check(!Is_Passive_Or_Neutral_House(false, false, false, "Nod"), "Nod is not passive/neutral");

	// TSPIKE, CAHOSP, CITY19, CA0008, CAARMR (TechBuilding=yes) keep Full_Name() when Neutral or captured.
	Check(Keep_Building_Hover_Name(false, true, true, false, false), "uncaptured neutral TechBuilding keeps Full_Name");
	Check(Keep_Building_Hover_Name(false, true, false, true, false), "captured enemy TechBuilding keeps Full_Name");
	// Passive non-tech civilian buildings keep Full_Name when non-hostile, mask when hostile.
	Check(Keep_Building_Hover_Name(false, false, true, false, false), "non-hostile passive civilian building keeps Full_Name");
	Check(!Keep_Building_Hover_Name(false, false, true, true, false), "hostile passive non-tech building masks name");
	// Regular active enemy buildings still mask unless Nominal or allied/shared view.
	Check(!Keep_Building_Hover_Name(false, false, false, true, false), "enemy active non-tech building shows Enemy Structure");
	Check(Keep_Building_Hover_Name(false, false, false, true, true), "allied/shared view building keeps Full_Name");
	Check(Keep_Building_Hover_Name(true, false, false, true, false), "Nominal building keeps Full_Name");
	Check(Keep_Techno_Hover_Name(false, true, false), "skirmish passive non-nominal vehicle (TRUCKA/TRUCKB) keeps Full_Name");
	Check(!Keep_Techno_Hover_Name(false, false, false), "active enemy non-nominal vehicle masks name");
	Check(Keep_Techno_Hover_Name(true, false, false), "Nominal vehicle keeps Full_Name");

	// Item 21: Damaged ruin/civilian vs powered faction building sparking audio gate.
	Check(!Is_Powered_Damage_Source(0.25, 0, 0, false, "ABAN01", true, true), "damaged neutral ABAN01 stays silent");
	Check(!Is_Powered_Damage_Source(0.25, 0, 10, true, "ABAN04", true, false), "damaged ABAN* stays silent even if faction/powered");
	Check(!Is_Powered_Damage_Source(0.25, 0, 0, false, "CITY19", true, true), "damaged unpowered neutral CITY19 stays silent");
	Check(!Is_Powered_Damage_Source(0.25, 0, 0, false, "CA0008", true, false), "damaged unpowered faction shell stays silent");
	Check(!Is_Powered_Damage_Source(0.25, 100, 0, false, "GAPOWR", true, true), "damaged neutral power structure stays silent");
	Check(!Is_Powered_Damage_Source(0.50, 100, 0, false, "GAPOWR", true, false), "healthy faction power plant at 50% stays silent");
	Check(!Is_Powered_Damage_Source(0.25, 100, 0, false, "GAPOWR", false, false), "unowned structure stays silent");
	Check(Is_Powered_Damage_Source(0.25, 100, 0, false, "GAPOWR", true, false), "damaged faction power generator sparks");
	Check(Is_Powered_Damage_Source(0.25, 0, 50, true, "GAWEAP", true, false), "damaged powered faction consumer sparks");

	// Item 14: Rear selection bracket depth code matches world depth bias and clamp.
	Check(Rear_Bracket_Depth_Code(false, 400.0f, 100, 100) == 0.0f, "front bracket passes unoccluded depth code 0");
	Check(std::fabs(Rear_Bracket_Depth_Code(true, 400.0f, 100, 100) - (32768.0f - 402.0f)) < 0.01f, "rear base vertex gets -2 ground row bias");
	Check(std::fabs(Rear_Bracket_Depth_Code(true, 400.0f, 300, 100) - (32768.0f - 398.0f)) < 0.01f, "rear roof vertex gets +2 bias");
	Check(Rear_Bracket_Depth_Code(true, 50000.0f, 100, 100) == 1.0f, "rear depth clamps at lower bound 1.0");
	Check(Rear_Bracket_Depth_Code(true, -50000.0f, 100, 100) == 65534.0f, "rear depth clamps at upper bound 65534.0");

	std::printf("\n%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
