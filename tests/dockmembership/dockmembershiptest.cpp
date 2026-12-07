/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carryallrules.h"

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

} // namespace


int main()
{
	using namespace CarryallRules;

	Check(Can_Dock_Helipad(true, false, true), "VTOL aircraft in Dock list may dock on helipad");
	Check(!Can_Dock_Helipad(true, false, false), "VTOL aircraft outside Dock list is rejected by helipad");
	Check(!Can_Dock_Helipad(true, true, true), "HTOL aircraft is rejected by helipad");
	Check(!Can_Dock_Helipad(false, false, true), "non-aircraft is rejected by helipad");

	Check(Can_Dock_Airstrip(true, true, true), "HTOL aircraft in Dock list may dock on airstrip");
	Check(!Can_Dock_Airstrip(true, true, false), "HTOL aircraft outside Dock list is rejected by airstrip");
	Check(!Can_Dock_Airstrip(true, false, true), "VTOL aircraft is rejected by airstrip");

	Check(Can_Dock_Resource(true, true, true, true, false, false), "allied harvester in Dock list may dock at free refinery");
	Check(!Can_Dock_Resource(true, true, false, true, false, false), "harvester outside Dock list cannot dock at refinery/waste");
	Check(!Can_Dock_Resource(true, false, true, true, false, false), "non-matching unit role is rejected");
	Check(!Can_Dock_Resource(true, true, true, false, false, false), "non-allied harvester is rejected");
	Check(!Can_Dock_Resource(true, true, true, true, false, true), "occupied refinery rejects outside ScenarioInit");
	Check(Can_Dock_Resource(true, true, true, true, true, true), "ScenarioInit still allows occupied dock setup");

	return(Failures == 0 ? 0 : 1);
}
